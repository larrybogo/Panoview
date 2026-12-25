// viewer.cpp - OpenGL 360 panorama viewer
#include "viewer.h"
#include "shaders.h"

#include <QCursor>
#include <QDir>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QFocusEvent>
#include <QFutureWatcher>
#include <QHideEvent>
#include <QKeyEvent>
#include <QMenu>
#include <QAction>
#include <QMimeData>
#include <QMouseEvent>
#include <QOpenGLContext>
#include <QOpenGLShaderProgram>
#include <QShowEvent>
#include <QSurfaceFormat>
#include <QUrl>
#include <QVector2D>
#include <QWheelEvent>
#include <QtConcurrent>
#include <QDebug>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <exception>
#include <limits>
#include <new>

#ifndef GL_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_TEXTURE_MAX_ANISOTROPY_EXT 0x84FE
#endif
#ifndef GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT 0x84FF
#endif
#ifndef GL_TEXTURE_FREE_MEMORY_ATI
#define GL_TEXTURE_FREE_MEMORY_ATI 0x87FC
#endif
#ifndef GL_GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX
#define GL_GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX 0x9049
#endif

namespace {
constexpr double kBaseRadiansPerPixel = 0.005;
constexpr double kAutoResumeDelayMs = 2500.0;
constexpr double kInertiaDamping = 3.2;
constexpr double kInertiaMinSpeed = 0.03;
constexpr double kInertiaMaxSpeed = 5.0;
constexpr double kSmoothingTimeConstant = 0.09;

QString nativeAbsolutePath(const QString &path)
{
    return QFileInfo(path).absoluteFilePath();
}
} // namespace

Viewer::Viewer(QWidget *parent) : QOpenGLWidget(parent)
{
    setFocusPolicy(Qt::StrongFocus);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setAcceptDrops(true);

    QSurfaceFormat format = this->format();
    format.setSwapInterval(1); // vsync to prevent CPU spinning
    setFormat(format);

    m_clock.start();
    m_lastTick.start();
    m_loaderPool.setMaxThreadCount(1);

    m_uploadTimer = new QTimer(this);
    m_uploadTimer->setSingleShot(true);
    m_uploadTimer->setInterval(0);
    connect(m_uploadTimer, &QTimer::timeout, this, &Viewer::uploadNextLayer);

    m_animTimer = new QTimer(this);
    m_animTimer->setInterval(16);
    connect(m_animTimer, &QTimer::timeout, this, &Viewer::animationTick);
}

Viewer::~Viewer()
{
    ++m_loadGeneration;
    if (m_loadCancel)
        m_loadCancel->store(true);
    if (m_animTimer)
        m_animTimer->stop();
    if (m_uploadTimer)
        m_uploadTimer->stop();

    if (m_glReady && context() && context()->isValid()) {
        makeCurrent();
        if (m_uploading.id != 0)
            glDeleteTextures(1, &m_uploading.id);
        if (m_texture.id != 0)
            glDeleteTextures(1, &m_texture.id);
        if (m_vao != 0)
            glDeleteVertexArrays(1, &m_vao);
        if (m_vbo != 0)
            glDeleteBuffers(1, &m_vbo);
        if (m_ebo != 0)
            glDeleteBuffers(1, &m_ebo);
        delete m_program;
        m_program = nullptr;
        doneCurrent();
    } else {
        delete m_program;
        m_program = nullptr;
    }

    m_uploading = TextureData();
    m_texture = TextureData();
    m_uploadSource = QImage();
    m_tileBuffer = QByteArray();
}

void Viewer::loadImage(const QString &path)
{
    m_retryCount = 0;
    requestLoad(path);
}

void Viewer::requestLoad(const QString &path)
{
    if (path.isEmpty())
        return;

    const QFileInfo info(path);
    const QString absolutePath = nativeAbsolutePath(path);

    if (!info.exists() || !info.isFile()) {
        emit imageLoadFailed(absolutePath, tr("File not found: %1").arg(absolutePath));
        return;
    }
    if (!isSupportedImageFile(absolutePath)) {
        emit imageLoadFailed(absolutePath,
                             tr("Unsupported file type \".%1\". Supported formats: JPEG, PNG, TIFF, WebP and BMP.")
                                 .arg(info.suffix()));
        return;
    }

    ++m_loadGeneration;
    if (m_loadCancel)
        m_loadCancel->store(true);
    m_loadCancel = std::make_shared<std::atomic_bool>(false);

    cancelUpload();

    m_loadingPath = absolutePath;
    m_loadStartMs = nowMs();
    emit imageLoadStarted(absolutePath);

    if (!m_glReady) {
        m_pendingLoadPath = absolutePath;
        return;
    }
    m_pendingLoadPath.clear();

    ImageLoadSettings settings;
    settings.maxTextureSize = m_maxTextureSize;
    settings.textureBudgetBytes = m_textureBudgetBytes;

    const auto cancel = m_loadCancel;
    const quint64 generation = m_loadGeneration;
    auto *watcher = new QFutureWatcher<ImageLoadResult>(this);
    connect(watcher, &QFutureWatcher<ImageLoadResult>::finished, this,
            [this, watcher, generation, absolutePath]() {
                const ImageLoadResult result = watcher->result();
                watcher->deleteLater();
                if (generation != m_loadGeneration)
                    return;
                handleDecoded(absolutePath, result);
            });

    watcher->setFuture(QtConcurrent::run(&m_loaderPool,
        [absolutePath, settings, cancel]() -> ImageLoadResult {
            try {
                return loadImageForGpu(absolutePath, settings, cancel);
            } catch (const std::bad_alloc &) {
                ImageLoadResult r;
                r.cancelled = cancel && cancel->load();
                r.error = QStringLiteral("Not enough memory to load this panorama.");
                return r;
            } catch (const std::exception &e) {
                ImageLoadResult r;
                r.cancelled = cancel && cancel->load();
                r.error = QStringLiteral("Unexpected image loading error: %1")
                              .arg(QString::fromUtf8(e.what()));
                return r;
            }
        }));
}

void Viewer::handleDecoded(const QString &path, const ImageLoadResult &result)
{
    if (result.cancelled)
        return;

    if (!result.error.isEmpty()) {
        m_loadingPath.clear();
        emit imageLoadFailed(path, result.error);
        return;
    }
    if (result.image.isNull()) {
        m_loadingPath.clear();
        emit imageLoadFailed(path, tr("The image \"%1\" could not be decoded.").arg(QFileInfo(path).fileName()));
        return;
    }

    m_uploadSource = result.image;
    m_uploadLayout = result.layout;
    m_uploadSourceSize = result.sourceSize;
    m_uploadPath = path;
    m_uploadDecodeMs = result.decodeMs;

    // Keep the old panorama visible while the new one uploads, unless keeping
    // both textures would exceed the configured/available texture budget.
    if (m_texture.id != 0
        && (m_texture.layout.textureBytes + result.layout.textureBytes) > m_textureBudgetBytes) {
        releaseCurrentTexture();
    }

    beginUpload();
}

void Viewer::beginUpload()
{
    if (!m_glReady || !context() || !context()->isValid() || m_uploadSource.isNull()
        || m_uploadLayout.layers <= 0) {
        return;
    }

    if (m_uploadTimer)
        m_uploadTimer->stop();
    m_uploading = TextureData();
    m_uploading.layout = m_uploadLayout;
    m_uploading.sourceSize = m_uploadSourceSize;
    m_uploading.imageW = m_uploadSource.width();
    m_uploading.imageH = m_uploadSource.height();
    m_uploadNextLayer = 0;
    m_uploadActive = true;

    makeCurrent();
    while (glGetError() != GL_NO_ERROR) {
    }

    glGenTextures(1, &m_uploading.id);
    glBindTexture(GL_TEXTURE_2D_ARRAY, m_uploading.id);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    if (m_anisotropy > 1.0f)
        glTexParameterf(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAX_ANISOTROPY_EXT, m_anisotropy);

    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8,
                 m_uploadLayout.layerW, m_uploadLayout.layerH, m_uploadLayout.layers,
                 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);

    const GLenum error = glGetError();
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    doneCurrent();

    if (error != GL_NO_ERROR) {
        failUpload(tr("The GPU could not allocate a %1 × %2 × %3 texture (OpenGL error 0x%4).")
                       .arg(m_uploadLayout.layerW)
                       .arg(m_uploadLayout.layerH)
                       .arg(m_uploadLayout.layers)
                       .arg(QString::number(error, 16)));
        return;
    }

    qDebug() << "PanoView: uploading" << QFileInfo(m_uploadPath).fileName()
             << "source" << m_uploadSourceSize << "render" << m_uploadSource.size()
             << "tiles" << m_uploadLayout.cols << "x" << m_uploadLayout.rows
             << "layers" << m_uploadLayout.layers << "bytes" << m_uploadLayout.textureBytes;

    m_uploadTimer->start();
}

void Viewer::uploadNextLayer()
{
    if (!m_uploadActive || !m_uploading.isValid())
        return;

    if (m_uploadNextLayer >= m_uploadLayout.layers) {
        finishUpload();
        return;
    }

    if (!uploadTileBuffer(m_uploadNextLayer)) {
        if (m_uploadActive)
            failUpload(tr("Uploading a panorama tile failed."));
        return;
    }

    ++m_uploadNextLayer;
    if (!m_uploadActive)
        return;

    if (m_uploadNextLayer >= m_uploadLayout.layers)
        finishUpload();
    else
        m_uploadTimer->start();
}

bool Viewer::uploadTileBuffer(int layer)
{
    const TileLayout &layout = m_uploadLayout;
    const int col = layer % layout.cols;
    const int row = layer / layout.cols;
    const int sourceW = m_uploadSource.width();
    const int sourceH = m_uploadSource.height();
    const int sourceStride = m_uploadSource.bytesPerLine();
    const uchar *sourceBits = m_uploadSource.constBits();
    if (!sourceBits || sourceW <= 0 || sourceH <= 0)
        return false;

    const qint64 needed64 = qint64(layout.layerW) * layout.layerH * 4;
    if (needed64 <= 0 || needed64 > std::numeric_limits<int>::max())
        return false;
    const int needed = int(needed64);
    if (m_tileBuffer.size() != needed)
        m_tileBuffer = QByteArray(needed, Qt::Uninitialized);
    uchar *destination = reinterpret_cast<uchar *>(m_tileBuffer.data());

    const int x0 = col * layout.tileW;
    const int y0 = row * layout.tileH;

    for (int ly = 0; ly < layout.layerH; ++ly) {
        const int sourceY = qBound(0, y0 - layout.pad + ly, sourceH - 1);
        const uchar *sourceRow = sourceBits + qint64(sourceY) * sourceStride;
        uchar *destinationRow = destination + qint64(ly) * layout.layerW * 4;

        int sourceX = x0 - layout.pad;
        sourceX %= sourceW;
        if (sourceX < 0)
            sourceX += sourceW;

        int copied = 0;
        int remaining = layout.layerW;
        while (remaining > 0) {
            const int chunk = qMin(remaining, sourceW - sourceX);
            std::memcpy(destinationRow + qint64(copied) * 4,
                        sourceRow + qint64(sourceX) * 4,
                        size_t(chunk) * 4);
            copied += chunk;
            remaining -= chunk;
            sourceX = 0;
        }
    }

    if (!m_glReady || !context() || !context()->isValid())
        return false;

    makeCurrent();
    glBindTexture(GL_TEXTURE_2D_ARRAY, m_uploading.id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, layer,
                    layout.layerW, layout.layerH, 1,
                    GL_RGBA, GL_UNSIGNED_BYTE, m_tileBuffer.constData());
    const GLenum error = glGetError();
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    doneCurrent();

    if (error != GL_NO_ERROR) {
        failUpload(tr("Uploading a panorama tile failed (OpenGL error 0x%1).")
                       .arg(QString::number(error, 16)));
        return false;
    }
    return true;
}

void Viewer::finishUpload()
{
    if (m_uploadTimer)
        m_uploadTimer->stop();
    if (!m_uploading.isValid() || !m_glReady || !context() || !context()->isValid()) {
        failUpload(tr("The OpenGL context is not available."));
        return;
    }

    makeCurrent();
    glBindTexture(GL_TEXTURE_2D_ARRAY, m_uploading.id);
    while (glGetError() != GL_NO_ERROR) {
    }
    glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
    const GLenum error = glGetError();
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);

    if (error != GL_NO_ERROR) {
        doneCurrent();
        failUpload(tr("Generating texture mipmaps failed (OpenGL error 0x%1).")
                       .arg(QString::number(error, 16)));
        return;
    }

    if (m_texture.id != 0)
        glDeleteTextures(1, &m_texture.id);
    doneCurrent();

    const QString previousPath = m_imagePath;
    m_texture = m_uploading;
    m_imagePath = m_uploadPath;
    m_sourceSize = m_uploadSourceSize;
    m_renderSize = QSize(m_uploadSource.width(), m_uploadSource.height());
    m_lastDecodeMs = m_uploadDecodeMs;
    m_lastTotalLoadMs = nowMs() - m_loadStartMs;

    const bool restoreView = (previousPath != m_imagePath);
    const QString loadedPath = m_imagePath;
    const QSize loadedSourceSize = m_sourceSize;
    const QSize loadedRenderSize = m_renderSize;

    if (restoreView) {
        ViewState state;
        if (state.load(loadedPath)) {
            m_yaw = state.yaw;
            m_pitch = state.pitch;
            m_fov = state.fov;
        } else {
            m_yaw = ViewState::kDefaultYaw;
            m_pitch = ViewState::kDefaultPitch;
            m_fov = ViewState::kDefaultFov;
        }
        m_fovTarget = m_fov;
        m_resetActive = false;
        m_inertiaActive = false;
        m_inertiaYaw = 0.0;
        m_inertiaPitch = 0.0;
    }

    m_uploadActive = false;
    m_uploading = TextureData();
    m_uploadSource = QImage();
    m_tileBuffer = QByteArray();
    m_uploadNextLayer = 0;
    m_uploadPath.clear();
    m_uploadLayout = TileLayout();
    m_loadingPath.clear();
    m_retryCount = 0;
    setCursor(Qt::OpenHandCursor);

    qDebug() << "PanoView: displayed" << QFileInfo(loadedPath).fileName()
             << "source" << loadedSourceSize << "render" << loadedRenderSize
             << "layers" << m_texture.layout.layers << "in" << m_lastTotalLoadMs << "ms";

    emit imageLoaded(loadedPath);
    if (restoreView)
        emit viewChanged(m_yaw, m_pitch, m_fov);
    emit imageInfoChanged();
    if (loadedSourceSize.isValid() && loadedRenderSize != loadedSourceSize) {
        emit notification(tr("Displaying at %1 × %2 (source %3 × %4) to fit the GPU texture budget.")
                              .arg(loadedRenderSize.width())
                              .arg(loadedRenderSize.height())
                              .arg(loadedSourceSize.width())
                              .arg(loadedSourceSize.height()));
    }

    updateAnimationTimer();
    update();
}

void Viewer::failUpload(const QString &reason)
{
    qWarning() << "PanoView:" << reason;

    if (m_uploadTimer)
        m_uploadTimer->stop();
    m_uploadActive = false;
    if (m_uploading.id != 0) {
        deleteTextureId(m_uploading.id);
        m_uploading = TextureData();
    }
    m_uploadSource = QImage();
    m_tileBuffer = QByteArray();
    m_uploadNextLayer = 0;

    const QString failedPath = m_uploadPath;
    m_uploadPath.clear();

    if (!failedPath.isEmpty() && m_retryCount < 3
        && m_textureBudgetBytes > 128LL * 1024 * 1024) {
        ++m_retryCount;
        m_textureBudgetBytes = qMax<qint64>(128LL * 1024 * 1024, m_textureBudgetBytes / 2);
        emit notification(tr("GPU memory limit reached — retrying the panorama at a lower resolution."));
        requestLoad(failedPath);
        return;
    }

    m_retryCount = 0;
    m_loadingPath.clear();
    emit imageLoadFailed(failedPath, reason + tr(" The panorama may be too large for the available GPU memory."));
}

void Viewer::cancelUpload()
{
    if (m_uploadTimer)
        m_uploadTimer->stop();
    m_uploadActive = false;
    if (m_uploading.id != 0) {
        deleteTextureId(m_uploading.id);
        m_uploading = TextureData();
    }
    m_uploadSource = QImage();
    m_tileBuffer = QByteArray();
    m_uploadNextLayer = 0;
    m_uploadPath.clear();
    m_uploadLayout = TileLayout();
}

void Viewer::releaseCurrentTexture()
{
    if (m_texture.id != 0) {
        deleteTextureId(m_texture.id);
        m_texture = TextureData();
    }
    m_sourceSize = QSize();
    m_renderSize = QSize();
    emit imageInfoChanged();
}

void Viewer::deleteTextureId(GLuint id)
{
    if (id == 0 || !m_glReady || !context() || !context()->isValid())
        return;
    makeCurrent();
    glDeleteTextures(1, &id);
    doneCurrent();
}

void Viewer::initializeGL()
{
    initializeOpenGLFunctions();

    const bool reinitialised = m_contextCreated;
    m_contextCreated = true;
    m_glReady = true;

    GLint maxTexture = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxTexture);
    m_maxTextureSize = maxTexture > 0 ? int(maxTexture) : 4096;

    const GLubyte *renderer = glGetString(GL_RENDERER);
    const GLubyte *glVersion = glGetString(GL_VERSION);
    m_renderer = renderer ? QString::fromLatin1(reinterpret_cast<const char *>(renderer)) : QString();
    m_glVersion = glVersion ? QString::fromLatin1(reinterpret_cast<const char *>(glVersion)) : QString();

    m_textureBudgetBytes = textureBudgetForContext();

    m_anisotropy = 1.0f;
    if (context()->hasExtension(QByteArrayLiteral("GL_EXT_texture_filter_anisotropic"))
        || context()->hasExtension(QByteArrayLiteral("GL_ARB_texture_filter_anisotropic"))) {
        GLfloat maxAnisotropy = 1.0f;
        glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &maxAnisotropy);
        if (maxAnisotropy > 1.0f)
            m_anisotropy = qMin(8.0f, maxAnisotropy);
    }

    qDebug().noquote() << "PanoView: OpenGL" << m_glVersion << "on" << m_renderer
                       << "max texture" << m_maxTextureSize
                       << "anisotropy" << m_anisotropy
                       << "texture budget" << (m_textureBudgetBytes / (1024 * 1024)) << "MB"
                       << "(" << m_textureBudgetSource << ")";

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glClearColor(0.045f, 0.045f, 0.05f, 1.0f);

    delete m_program;
    m_program = new QOpenGLShaderProgram(this);
    if (!m_program->addShaderFromSourceCode(QOpenGLShader::Vertex, vertexShaderSource)
        || !m_program->addShaderFromSourceCode(QOpenGLShader::Fragment, fragmentShaderSource)) {
        qWarning() << "PanoView: shader compilation failed:" << m_program->log();
    }
    if (!m_program->link())
        qWarning() << "PanoView: shader link failed:" << m_program->log();

    const float vertices[] = { -1, -1, 1, -1, 1, 1, -1, 1 };
    const GLuint indices[] = { 0, 1, 2, 2, 3, 0 };
    glGenVertexArrays(1, &m_vao);
    glGenBuffers(1, &m_vbo);
    glGenBuffers(1, &m_ebo);
    glBindVertexArray(m_vao);
    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(indices), indices, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);
    glEnableVertexAttribArray(0);
    glBindVertexArray(0);

    if (reinitialised) {
        // A new context invalidates every GL object owned by the old one.
        m_texture = TextureData();
        m_uploading = TextureData();
        if (m_uploadTimer)
            m_uploadTimer->stop();
        const bool wasUploading = m_uploadActive && !m_uploadSource.isNull();
        m_uploadActive = false;
        if (wasUploading) {
            QTimer::singleShot(0, this, [this]() { beginUpload(); });
        } else {
            m_tileBuffer = QByteArray();
            if (m_loadingPath.isEmpty() && !m_imagePath.isEmpty()) {
                const QString reloadPath = m_imagePath;
                QTimer::singleShot(0, this, [this, reloadPath]() { requestLoad(reloadPath); });
            }
        }
    } else if (!m_pendingLoadPath.isEmpty()) {
        const QString pending = m_pendingLoadPath;
        m_pendingLoadPath.clear();
        QTimer::singleShot(0, this, [this, pending]() { requestLoad(pending); });
    }

    emit imageInfoChanged();
}

void Viewer::paintGL()
{
    glClear(GL_COLOR_BUFFER_BIT);
    if (!m_program || !m_texture.isValid())
        return;

    const TileLayout &layout = m_texture.layout;
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, m_texture.id);
    m_program->bind();
    m_program->setUniformValue("equirect", 0);
    m_program->setUniformValue("yaw", float(m_yaw));
    m_program->setUniformValue("pitch", float(m_pitch));
    m_program->setUniformValue("fov", float(m_fov));
    m_program->setUniformValue("resolution", QVector2D(float(m_winWidth), float(m_winHeight)));
    m_program->setUniformValue("imageSize", QVector2D(float(layout.imageW), float(layout.imageH)));
    m_program->setUniformValue("tileSize", QVector2D(float(layout.tileW), float(layout.tileH)));
    m_program->setUniformValue("gridSize", QVector2D(float(layout.cols), float(layout.rows)));
    m_program->setUniformValue("layerSize", QVector2D(float(layout.layerW), float(layout.layerH)));
    m_program->setUniformValue("pad", float(layout.pad));

    glBindVertexArray(m_vao);
    glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, nullptr);
    glBindVertexArray(0);
    m_program->release();
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
}

void Viewer::resizeGL(int w, int h)
{
    m_winWidth = w;
    m_winHeight = h;
    glViewport(0, 0, w, h);
}

void Viewer::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton) {
        m_dragging = true;
        m_dragMoved = false;
        m_lastPos = e->position().toPoint();
        m_moveClock.restart();
        m_dragVelYaw = 0.0;
        m_dragVelPitch = 0.0;
        cancelResetAnimation();
        stopInertia();
        if (m_autoRotate)
            m_autoSuppressUntil = nowMs() + kAutoResumeDelayMs;
        setCursor(Qt::ClosedHandCursor);
        setFocus(Qt::MouseFocusReason);
        e->accept();
        return;
    }

    if (e->button() == Qt::RightButton) {
        QMenu menu(this);
        QAction *resetAct = menu.addAction(tr("Reset View"));
        connect(resetAct, &QAction::triggered, this, [this]() { resetView(true); });
        QAction *saveAct = menu.addAction(tr("Save Default View"));
        connect(saveAct, &QAction::triggered, this, &Viewer::saveCurrentView);
        menu.addSeparator();
        QAction *autoAct = menu.addAction(tr("Auto-rotate"));
        autoAct->setCheckable(true);
        autoAct->setChecked(m_autoRotate);
        connect(autoAct, &QAction::toggled, this, &Viewer::setAutoRotate);
        menu.exec(e->globalPosition().toPoint());
        e->accept();
        return;
    }

    QOpenGLWidget::mousePressEvent(e);
}

void Viewer::mouseMoveEvent(QMouseEvent *e)
{
    if (!m_dragging) {
        QOpenGLWidget::mouseMoveEvent(e);
        return;
    }

    if (!(e->buttons() & Qt::LeftButton)) {
        // The release was missed (focus change, window manager quirk, ...).
        m_dragging = false;
        startInertia();
        setCursor(m_texture.isValid() ? Qt::OpenHandCursor : Qt::ArrowCursor);
        e->accept();
        return;
    }

    const QPoint position = e->position().toPoint();
    const double dx = position.x() - m_lastPos.x();
    const double dy = position.y() - m_lastPos.y();

    if (dx != 0.0 || dy != 0.0) {
        const double dt = m_moveClock.isValid()
                              ? qMax(0.001, m_moveClock.nsecsElapsed() / 1000000000.0)
                              : 0.016;
        m_moveClock.restart();

        // Scale movement with field of view so zoomed-in navigation is finer.
        const double radiansPerPixel = kBaseRadiansPerPixel * m_mouseSensitivity
                                       * (m_fov / ViewState::kDefaultFov);
        const double dYaw = dx * radiansPerPixel;
        const double dPitch = -dy * radiansPerPixel;

        m_yaw = ViewState::wrapYaw(m_yaw + dYaw);
        m_pitch = ViewState::clampPitch(m_pitch + dPitch);

        m_dragVelYaw = 0.55 * m_dragVelYaw + 0.45 * (dYaw / dt);
        m_dragVelPitch = 0.55 * m_dragVelPitch + 0.45 * (dPitch / dt);

        m_dragMoved = true;
        m_lastPos = position;
        noteManualNavigation();
        update();
        emitViewChanged();
    }
    e->accept();
}

void Viewer::mouseReleaseEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton && m_dragging) {
        m_dragging = false;
        if (m_autoRotate)
            m_autoSuppressUntil = nowMs() + kAutoResumeDelayMs;
        startInertia();
        setCursor(m_texture.isValid() ? Qt::OpenHandCursor : Qt::ArrowCursor);
        e->accept();
        return;
    }
    QOpenGLWidget::mouseReleaseEvent(e);
}

void Viewer::mouseDoubleClickEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton) {
        m_dragging = false;
        stopInertia();
        setCursor(m_texture.isValid() ? Qt::OpenHandCursor : Qt::ArrowCursor);
        resetView(true);
        e->accept();
        return;
    }
    QOpenGLWidget::mouseDoubleClickEvent(e);
}

void Viewer::wheelEvent(QWheelEvent *e)
{
    int delta = e->angleDelta().y();
    if (delta == 0)
        delta = e->pixelDelta().y();
    if (delta == 0) {
        e->ignore();
        return;
    }

    cancelResetAnimation();
    stopInertia();
    noteManualNavigation();

    const double factor = std::pow(0.9, double(delta) / 120.0);
    m_fovTarget = qBound(ViewState::kMinFov, m_fovTarget * factor, ViewState::kMaxFov);
    updateAnimationTimer();
    e->accept();
}

void Viewer::keyPressEvent(QKeyEvent *e)
{
    const double degree = ViewState::kPi / 180.0;
    bool handled = true;
    bool viewChanged = false;

    switch (e->key()) {
    case Qt::Key_Left:
    case Qt::Key_A:
        cancelResetAnimation();
        stopInertia();
        noteManualNavigation();
        m_yaw = ViewState::wrapYaw(m_yaw - degree);
        viewChanged = true;
        break;
    case Qt::Key_Right:
    case Qt::Key_D:
        cancelResetAnimation();
        stopInertia();
        noteManualNavigation();
        m_yaw = ViewState::wrapYaw(m_yaw + degree);
        viewChanged = true;
        break;
    case Qt::Key_Up:
    case Qt::Key_W:
        cancelResetAnimation();
        stopInertia();
        noteManualNavigation();
        m_pitch = ViewState::clampPitch(m_pitch + degree);
        viewChanged = true;
        break;
    case Qt::Key_Down:
        cancelResetAnimation();
        stopInertia();
        noteManualNavigation();
        m_pitch = ViewState::clampPitch(m_pitch - degree);
        viewChanged = true;
        break;
    case Qt::Key_S:
        if (e->modifiers() & Qt::ControlModifier) {
            saveCurrentView();
            viewChanged = false;
        } else {
            cancelResetAnimation();
            stopInertia();
            noteManualNavigation();
            m_pitch = ViewState::clampPitch(m_pitch - degree);
            viewChanged = true;
        }
        break;
    case Qt::Key_Plus:
    case Qt::Key_Equal:
        zoomIn();
        viewChanged = true;
        break;
    case Qt::Key_Minus:
    case Qt::Key_Underscore:
        zoomOut();
        viewChanged = true;
        break;
    case Qt::Key_Space:
        setAutoRotate(!m_autoRotate);
        viewChanged = false;
        break;
    case Qt::Key_R:
    case Qt::Key_Home:
        resetView(true);
        viewChanged = true;
        break;
    case Qt::Key_PageUp:
    case Qt::Key_BracketLeft:
        previousImage();
        viewChanged = false;
        break;
    case Qt::Key_PageDown:
    case Qt::Key_BracketRight:
        nextImage();
        viewChanged = false;
        break;
    default:
        handled = false;
        break;
    }

    if (!handled) {
        QOpenGLWidget::keyPressEvent(e);
        return;
    }

    e->accept();
    if (viewChanged) {
        update();
        emitViewChanged();
    }
}

void Viewer::focusOutEvent(QFocusEvent *e)
{
    m_dragging = false;
    stopInertia();
    setCursor(m_texture.isValid() ? Qt::OpenHandCursor : Qt::ArrowCursor);
    QOpenGLWidget::focusOutEvent(e);
}

void Viewer::hideEvent(QHideEvent *e)
{
    m_dragging = false;
    stopInertia();
    if (m_animTimer)
        m_animTimer->stop();
    QOpenGLWidget::hideEvent(e);
}

void Viewer::showEvent(QShowEvent *e)
{
    QOpenGLWidget::showEvent(e);
    m_lastTick.restart();
    updateAnimationTimer();
}

void Viewer::zoomIn()
{
    cancelResetAnimation();
    stopInertia();
    noteManualNavigation();
    m_fovTarget = qBound(ViewState::kMinFov, m_fovTarget * 0.85, ViewState::kMaxFov);
    updateAnimationTimer();
}

void Viewer::zoomOut()
{
    cancelResetAnimation();
    stopInertia();
    noteManualNavigation();
    m_fovTarget = qBound(ViewState::kMinFov, m_fovTarget / 0.85, ViewState::kMaxFov);
    updateAnimationTimer();
}

void Viewer::setDefaultView(double y, double p, double f)
{
    stopInertia();
    cancelResetAnimation();
    m_resetActive = false;
    m_yaw = ViewState::wrapYaw(y);
    m_pitch = ViewState::clampPitch(p);
    m_fov = ViewState::clampFov(f);
    m_fovTarget = m_fov;

    if (m_imagePath.isEmpty()) {
        emit notification(tr("No panorama is loaded."));
    } else {
        ViewState state;
        state.yaw = m_yaw;
        state.pitch = m_pitch;
        state.fov = m_fov;
        if (state.save(m_imagePath, m_sourceSize.width(), m_sourceSize.height()))
            emit notification(tr("Default view saved for %1").arg(QFileInfo(m_imagePath).fileName()));
        else
            emit notification(tr("Could not save the default view for %1").arg(QFileInfo(m_imagePath).fileName()));
    }

    updateAnimationTimer();
    update();
    emitViewChanged();
}

void Viewer::saveCurrentView()
{
    if (m_imagePath.isEmpty()) {
        emit notification(tr("No panorama is loaded."));
        return;
    }

    ViewState state;
    state.yaw = m_yaw;
    state.pitch = m_pitch;
    state.fov = m_fov;
    if (state.save(m_imagePath, m_sourceSize.width(), m_sourceSize.height()))
        emit notification(tr("Default view saved for %1").arg(QFileInfo(m_imagePath).fileName()));
    else
        emit notification(tr("Could not save the default view for %1").arg(QFileInfo(m_imagePath).fileName()));
}

void Viewer::resetView(bool animated)
{
    if (m_imagePath.isEmpty() && m_loadingPath.isEmpty() && !m_texture.isValid())
        return;

    double targetYaw = ViewState::kDefaultYaw;
    double targetPitch = ViewState::kDefaultPitch;
    double targetFov = ViewState::kDefaultFov;
    ViewState state;
    if (!m_imagePath.isEmpty() && state.load(m_imagePath)) {
        targetYaw = state.yaw;
        targetPitch = state.pitch;
        targetFov = state.fov;
    }

    stopInertia();
    noteManualNavigation();

    if (!animated) {
        m_resetActive = false;
        m_yaw = ViewState::wrapYaw(targetYaw);
        m_pitch = ViewState::clampPitch(targetPitch);
        m_fov = ViewState::clampFov(targetFov);
        m_fovTarget = m_fov;
        updateAnimationTimer();
        update();
        emitViewChanged();
        return;
    }

    m_targetYaw = ViewState::wrapYaw(targetYaw);
    m_targetPitch = ViewState::clampPitch(targetPitch);
    m_targetFov = ViewState::clampFov(targetFov);
    m_fovTarget = m_targetFov;
    m_resetActive = true;
    m_lastTick.restart();
    updateAnimationTimer();
}

void Viewer::setMouseSensitivity(double sensitivity)
{
    m_mouseSensitivity = qBound(0.1, sensitivity, 5.0);
}

void Viewer::setInertiaEnabled(bool enabled)
{
    if (m_inertiaEnabled == enabled)
        return;
    m_inertiaEnabled = enabled;
    if (!enabled)
        stopInertia();
}

void Viewer::setAutoRotate(bool enabled)
{
    if (m_autoRotate == enabled)
        return;
    m_autoRotate = enabled;
    if (enabled) {
        m_autoSuppressUntil = 0;
        m_lastTick.restart();
    }
    updateAnimationTimer();
    emit autoRotateChanged(enabled);
}

void Viewer::setAutoRotateSpeed(double degreesPerSecond)
{
    m_autoRotateSpeed = qBound(0.5, degreesPerSecond, 60.0);
}

void Viewer::setAutoRotateResume(bool resume)
{
    m_autoRotateResume = resume;
}

void Viewer::previousImage()
{
    const QStringList images = navigationList();
    if (images.size() < 2)
        return;

    const QString base = !m_loadingPath.isEmpty() ? m_loadingPath : m_imagePath;
    const int index = images.indexOf(base);
    if (index < 0)
        return;

    const int previous = (index - 1 + images.size()) % images.size();
    loadImage(images.at(previous));
}

void Viewer::nextImage()
{
    const QStringList images = navigationList();
    if (images.size() < 2)
        return;

    const QString base = !m_loadingPath.isEmpty() ? m_loadingPath : m_imagePath;
    const int index = images.indexOf(base);
    if (index < 0)
        return;

    const int next = (index + 1) % images.size();
    loadImage(images.at(next));
}

void Viewer::setPlaylist(const QStringList &paths)
{
    m_playlist.clear();
    for (const QString &path : paths) {
        const QString absolute = nativeAbsolutePath(path);
        if (isSupportedImageFile(absolute))
            m_playlist << absolute;
    }
    m_playlist.removeDuplicates();
}

bool Viewer::removeFromNavigation(const QString &path)
{
    const QString absolute = nativeAbsolutePath(path);
    const QStringList images = navigationList();
    if (images.size() <= 1 || !images.contains(absolute))
        return false;

    const QString base = !m_loadingPath.isEmpty() ? m_loadingPath : m_imagePath;
    const int currentIndex = images.indexOf(base);
    QStringList remaining = images;
    remaining.removeAll(absolute);

    setPlaylist(remaining);
    if (base == absolute) {
        const int target = qMin(qMax(currentIndex, 0), remaining.size() - 1);
        loadImage(remaining.at(target));
    }
    return true;
}

QStringList Viewer::navigationList() const
{
    if (!m_playlist.isEmpty())
        return m_playlist;

    const QString base = !m_loadingPath.isEmpty() ? m_loadingPath : m_imagePath;
    if (base.isEmpty())
        return {};

    const QDir directory = QFileInfo(base).absoluteDir();
    const QFileInfoList files = directory.entryInfoList(supportedImagePatterns(),
                                                        QDir::Files | QDir::Readable,
                                                        QDir::Name);
    QStringList images;
    for (const QFileInfo &file : files)
        images << file.absoluteFilePath();
    return images;
}

void Viewer::noteManualNavigation()
{
    if (!m_autoRotate)
        return;
    if (!m_autoRotateResume) {
        m_autoRotate = false;
        emit autoRotateChanged(false);
        updateAnimationTimer();
    } else {
        m_autoSuppressUntil = nowMs() + kAutoResumeDelayMs;
    }
}

void Viewer::stopInertia()
{
    if (m_inertiaActive) {
        m_inertiaActive = false;
        m_inertiaYaw = 0.0;
        m_inertiaPitch = 0.0;
    }
    updateAnimationTimer();
}

void Viewer::startInertia()
{
    m_inertiaActive = false;
    m_inertiaYaw = 0.0;
    m_inertiaPitch = 0.0;

    if (m_inertiaEnabled && m_dragMoved && m_moveClock.isValid()
        && m_moveClock.elapsed() <= 120) {
        const double yawSpeed = qBound(-kInertiaMaxSpeed, m_dragVelYaw, kInertiaMaxSpeed);
        const double pitchSpeed = qBound(-kInertiaMaxSpeed, m_dragVelPitch, kInertiaMaxSpeed);
        if (std::hypot(yawSpeed, pitchSpeed) >= kInertiaMinSpeed) {
            m_inertiaYaw = yawSpeed;
            m_inertiaPitch = pitchSpeed;
            m_inertiaActive = true;
            m_lastTick.restart();
        }
    }
    updateAnimationTimer();
}

void Viewer::cancelResetAnimation()
{
    if (!m_resetActive)
        return;
    m_resetActive = false;
    m_targetYaw = m_yaw;
    m_targetPitch = m_pitch;
    m_targetFov = m_fov;
    m_fovTarget = m_fov;
    updateAnimationTimer();
}

void Viewer::emitViewChanged()
{
    emit viewChanged(m_yaw, m_pitch, m_fov);
}

void Viewer::updateAnimationTimer()
{
    const bool zooming = std::abs(m_fovTarget - m_fov) > 0.01;
    const bool autoRotationActive = m_autoRotate && !m_dragging;
    const bool needed = m_resetActive || m_inertiaActive || zooming || autoRotationActive;

    if (needed) {
        if (!m_animTimer->isActive()) {
            m_lastTick.restart();
            m_animTimer->start();
        }
    } else if (m_animTimer->isActive()) {
        m_animTimer->stop();
    }
}

void Viewer::animationTick()
{
    const double dt = qBound(0.001, m_lastTick.nsecsElapsed() / 1000000000.0, 0.1);
    m_lastTick.restart();
    bool changed = false;

    if (m_resetActive) {
        const double blend = 1.0 - std::exp(-dt / kSmoothingTimeConstant);
        const double yawDelta = std::remainder(m_targetYaw - m_yaw, 2.0 * ViewState::kPi);
        m_yaw = ViewState::wrapYaw(m_yaw + yawDelta * blend);
        m_pitch = ViewState::clampPitch(m_pitch + (m_targetPitch - m_pitch) * blend);
        m_fov += (m_targetFov - m_fov) * blend;
        m_fovTarget = m_targetFov;
        changed = true;

        if (std::abs(yawDelta) < 0.0008
            && std::abs(m_targetPitch - m_pitch) < 0.0008
            && std::abs(m_targetFov - m_fov) < 0.01) {
            m_yaw = m_targetYaw;
            m_pitch = m_targetPitch;
            m_fov = m_targetFov;
            m_fovTarget = m_fov;
            m_resetActive = false;
        }
    } else {
        if (m_inertiaActive) {
            m_yaw += m_inertiaYaw * dt;
            m_pitch += m_inertiaPitch * dt;
            const double damping = std::exp(-kInertiaDamping * dt);
            m_inertiaYaw *= damping;
            m_inertiaPitch *= damping;
            if (m_pitch <= -ViewState::kPitchLimit || m_pitch >= ViewState::kPitchLimit) {
                m_pitch = ViewState::clampPitch(m_pitch);
                m_inertiaPitch = 0.0;
            }
            if (std::hypot(m_inertiaYaw, m_inertiaPitch) < kInertiaMinSpeed) {
                m_inertiaActive = false;
                m_inertiaYaw = 0.0;
                m_inertiaPitch = 0.0;
            }
            changed = true;
        }

        if (m_autoRotate && !m_dragging && !m_inertiaActive && nowMs() >= m_autoSuppressUntil) {
            m_yaw += (m_autoRotateSpeed * ViewState::kPi / 180.0) * dt;
            changed = true;
        }

        if (std::abs(m_fovTarget - m_fov) > 0.001) {
            const double blend = 1.0 - std::exp(-dt / kSmoothingTimeConstant);
            m_fov += (m_fovTarget - m_fov) * blend;
            if (std::abs(m_fovTarget - m_fov) < 0.02)
                m_fov = m_fovTarget;
            changed = true;
        }
    }

    if (changed) {
        m_yaw = ViewState::wrapYaw(m_yaw);
        m_pitch = ViewState::clampPitch(m_pitch);
        m_fov = ViewState::clampFov(m_fov);
        update();
        emitViewChanged();
    }

    updateAnimationTimer();
}

qint64 Viewer::textureBudgetForContext()
{
    constexpr qint64 kMiB = 1024LL * 1024LL;
    qint64 budget = 2048LL * kMiB; // 2 GiB default
    QString source = tr("default");

    bool ok = false;
    const int requestedMb = qEnvironmentVariableIntValue("PANOVIEW_TEXTURE_BUDGET_MB", &ok);
    if (ok && requestedMb > 0) {
        m_textureBudgetSource = tr("environment");
        return qBound<qint64>(128LL * kMiB, qint64(requestedMb) * kMiB, 16LL * 1024LL * kMiB);
    }

    // Software rasterisers report fictitious "free VRAM" figures (often a
    // small scratch allocation plus system memory), so use the predictable
    // default there. Hardware drivers that expose their free texture memory
    // let us avoid starting an upload that is guaranteed to fail.
    const QString renderer = m_renderer.toLower();
    const bool software = renderer.contains(QStringLiteral("llvmpipe"))
                          || renderer.contains(QStringLiteral("softpipe"))
                          || renderer.contains(QStringLiteral("swrast"))
                          || renderer.contains(QStringLiteral("swiftshader"))
                          || renderer.contains(QStringLiteral("software rasterizer"));
    if (software) {
        source = tr("software default");
    } else if (context()) {
        qint64 detectedBytes = 0;
        QString detectedSource;
        if (context()->hasExtension(QByteArrayLiteral("GL_NVX_gpu_memory_info"))) {
            GLint availableKb = 0;
            glGetIntegerv(GL_GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX, &availableKb);
            if (availableKb > 0) {
                detectedBytes = qint64(availableKb) * 1024LL;
                detectedSource = QStringLiteral("NVX");
            }
        } else if (context()->hasExtension(QByteArrayLiteral("GL_ATI_meminfo"))) {
            GLint info[4] = { 0, 0, 0, 0 };
            glGetIntegerv(GL_TEXTURE_FREE_MEMORY_ATI, info);
            if (info[0] > 0) {
                detectedBytes = qint64(info[0]) * 1024LL;
                detectedSource = QStringLiteral("ATI");
            }
        }
        if (detectedBytes > 0) {
            budget = detectedBytes / 2;
            source = tr("%1 VRAM").arg(detectedSource);
        }
    }

    m_textureBudgetSource = source;
    return qBound<qint64>(128LL * kMiB, budget, 4096LL * kMiB);
}

void Viewer::dragEnterEvent(QDragEnterEvent *e)
{
    if (e->mimeData()->hasUrls()) {
        e->acceptProposedAction();
        emit dragActiveChanged(true);
    } else {
        e->ignore();
    }
}

void Viewer::dragMoveEvent(QDragMoveEvent *e)
{
    if (e->mimeData()->hasUrls())
        e->acceptProposedAction();
    else
        e->ignore();
}

void Viewer::dragLeaveEvent(QDragLeaveEvent *e)
{
    emit dragActiveChanged(false);
    QOpenGLWidget::dragLeaveEvent(e);
}

void Viewer::dropEvent(QDropEvent *e)
{
    emit dragActiveChanged(false);
    if (!e->mimeData()->hasUrls()) {
        e->ignore();
        return;
    }

    QStringList supported;
    QStringList unsupported;
    for (const QUrl &url : e->mimeData()->urls()) {
        const QString local = url.toLocalFile();
        if (local.isEmpty()) {
            unsupported << url.toDisplayString();
            continue;
        }
        const QString absolute = nativeAbsolutePath(local);
        if (isSupportedImageFile(absolute))
            supported << absolute;
        else
            unsupported << local;
    }

    if (!supported.isEmpty()) {
        if (supported.size() > 1)
            setPlaylist(supported);
        else
            setPlaylist(QStringList());
        loadImage(supported.first());
    }

    emit filesDropped(supported, unsupported);
    e->acceptProposedAction();
}
