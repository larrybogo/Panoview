// viewer.cpp - OpenGL 360 panorama viewer
#include "viewer.h"
#include "shaders.h"
#include <QFileInfo>
#include <QDir>
#include <QScrollArea>
#include <QMenu>
#include <QMouseEvent>
#include <QMimeData>
#include <QWheelEvent>
#include <QKeyEvent>
#include <QFileDialog>
#include <QMessageBox>
#include <cmath>
#include <QDebug>
#include <QOpenGLExtraFunctions>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

Viewer::Viewer(QWidget *parent) : QOpenGLWidget(parent) {
    setFocusPolicy(Qt::StrongFocus);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    QSurfaceFormat format = this->format();
    format.setSwapInterval(1); // vsync to prevent CPU spinning
    setFormat(format);
}

void Viewer::loadImage(const QString &path) {
    QImage raw(path);
    if (raw.isNull()) {
        QMessageBox::critical(this, "Error", "Could not load image.");
        return;
    }
    // Downscale if image exceeds max texture dimension (prevents blur/GPU overload)
    const int MAX_DIM = 4096;
    if (raw.width() > MAX_DIM || raw.height() > MAX_DIM) {
        double scale = qMin((double)MAX_DIM / (double)raw.width(),
                            (double)MAX_DIM / (double)raw.height());
        int newW = qRound(raw.width() * scale);
        int newH = qRound(raw.height() * scale);
        qDebug() << "Downscaling" << raw.width() << "x" << raw.height()
                  << "to" << newW << "x" << newH;
        raw = raw.scaled(newW, newH, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    image = raw.convertToFormat(QImage::Format_RGB888);
    qDebug() << "Loading:" << path << "size:" << image.width() << "x" << image.height();
    if (image.isNull()) {
        QMessageBox::critical(this, "Error", "Could not load image.");
        return;
    }
    imagePath = path;
    emit imageLoaded(path);
    // Restore the saved default view when there is one; otherwise start level.
    ViewState state;
    if (state.load(path)) {
        yaw = state.yaw;
        pitch = state.pitch;
        fov = state.fov;
    } else {
        yaw = 0; pitch = 0; fov = 90;
    }
    if (texId != 0) {
        makeCurrent();
        glDeleteTextures(1, &texId);
        doneCurrent();
    }
    update();
    texId = 0; // force texture rebuild for new image
}

void Viewer::previousImage() {
    if (imagePath.isEmpty()) return;
    QFileInfo info(imagePath);
    QDir dir = info.absoluteDir();
    QStringList filters;
    filters << "*.jpg" << "*.jpeg" << "*.png";
    QFileInfoList files = dir.entryInfoList(filters, QDir::Files, QDir::Name);
    int idx = -1;
    for (int i = 0; i < files.size(); ++i) {
        if (files[i].absoluteFilePath() == imagePath) { idx = i; break; }
    }
    if (idx <= 0) return; // first or not found
    loadImage(files[idx - 1].absoluteFilePath());
}

void Viewer::nextImage() {
    if (imagePath.isEmpty()) return;
    QFileInfo info(imagePath);
    QDir dir = info.absoluteDir();
    QStringList filters;
    filters << "*.jpg" << "*.jpeg" << "*.png";
    QFileInfoList files = dir.entryInfoList(filters, QDir::Files, QDir::Name);
    int idx = -1;
    for (int i = 0; i < files.size(); ++i) {
        if (files[i].absoluteFilePath() == imagePath) { idx = i; break; }
    }
    if (idx < 0 || idx >= files.size() - 1) return; // last or not found
    loadImage(files[idx + 1].absoluteFilePath());
}

void Viewer::setDefaultView(double y, double p, double f) {
    yaw = y; pitch = p; fov = f;
    ViewState vs;
    vs.yaw = yaw; vs.pitch = pitch; vs.fov = fov;
    vs.save(imagePath);
}

void Viewer::saveCurrentView() {
    ViewState vs;
    vs.yaw = yaw; vs.pitch = pitch; vs.fov = fov;
    if (vs.save(imagePath)) {
        QMessageBox::information(this, "View Saved", "Default view saved successfully.");
    }
}

void Viewer::initializeGL() {
    initializeOpenGLFunctions();
    glClearColor(0.1f, 0.1f, 0.1f, 1.0f);
    glDisable(GL_DEPTH_TEST);
    program = new QOpenGLShaderProgram(this);
    program->addShaderFromSourceCode(QOpenGLShader::Vertex, vertexShaderSource);
    program->addShaderFromSourceCode(QOpenGLShader::Fragment, fragmentShaderSource);
    program->link();
    program->bind();
    float vertices[] = { -1,-1, 1,-1, 1,1, -1,1 };
    GLuint indices[] = { 0,1,2, 2,3,0 };
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glGenBuffers(1, &ebo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(indices), indices, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2*sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glBindVertexArray(0);

    if (texture) delete texture;
    texture = nullptr;
    texId = 0;
    if (!image.isNull()) {
        glGenTextures(1, &texId);
        glBindTexture(GL_TEXTURE_2D, texId);
        // QImage RGB888 scanlines are 4-byte aligned.  Asking GL for 1-byte
        // alignment made GL read each row three bytes short whenever the width
        // was not a multiple of 4, shearing/warping the texture.  The old
        // "blurred image" workaround set this to 1; use Qt's real alignment.
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, image.width(), image.height(),
                     0, GL_RGB, GL_UNSIGNED_BYTE, image.constBits());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
}

void Viewer::paintGL() {
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    // If image loaded but texture missing, create/update it here (context is current)
    if (!image.isNull() && texId == 0) {
        glGenTextures(1, &texId);
        glBindTexture(GL_TEXTURE_2D, texId);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, image.width(), image.height(),
                     0, GL_RGB, GL_UNSIGNED_BYTE, image.constBits());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    if (!program || texId == 0 || image.isNull()) return;
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texId);
    program->bind();
    program->setUniformValue("equirect", 0);
    program->setUniformValue("yaw", (float)yaw);
    program->setUniformValue("pitch", (float)pitch);
    program->setUniformValue("fov", (float)fov);
    program->setUniformValue("resolution", QVector2D((float)winWidth, (float)winHeight));
    glBindVertexArray(vao);
    glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, 0);
    glBindVertexArray(0);
    program->release();
}

void Viewer::resizeGL(int w, int h) {
    winWidth = w; winHeight = h;
    glViewport(0, 0, w, h);
}

void Viewer::mousePressEvent(QMouseEvent *e) {
    if (e->button() == Qt::LeftButton) { dragging = true; lastPos = e->position().toPoint(); }
    else if (e->button() == Qt::RightButton) {
        // Right-click context menu: Save Default View / Set as Default View
        QMenu menu(this);
        QAction *saveAct = menu.addAction("Save Default View");
        connect(saveAct, &QAction::triggered, this, &Viewer::saveCurrentView);
        QAction *setAct = menu.addAction("Set as Default View");
        connect(setAct, &QAction::triggered, this, &Viewer::saveCurrentView);
        menu.exec(e->globalPosition().toPoint());
    }
}

void Viewer::mouseMoveEvent(QMouseEvent *e) {
    if (dragging) {
        double dx = e->position().x() - lastPos.x();
        double dy = e->position().y() - lastPos.y();
        yaw += dx * 0.005;
        pitch -= dy * 0.005;
        pitch = std::max(-M_PI/2+0.01, std::min(M_PI/2-0.01, pitch));
        lastPos = e->position().toPoint();
        update();
        emit viewChanged(yaw, pitch, fov);
    }
}

void Viewer::wheelEvent(QWheelEvent *e) {
    fov += e->angleDelta().y() * 0.1;
    fov = std::max(20.0, std::min(120.0, fov));
    update();
    emit viewChanged(yaw, pitch, fov);
}

void Viewer::keyPressEvent(QKeyEvent *e) {
    double rad = 0.0174532925;
    switch (e->key()) {
        case Qt::Key_Left:  yaw -= rad; break;
        case Qt::Key_Right: yaw += rad; break;
        case Qt::Key_Up:    pitch += rad; break;
        case Qt::Key_Down:  pitch -= rad; break;
        case Qt::Key_W:     pitch += rad; break;
        case Qt::Key_A:     yaw -= rad; break;
        case Qt::Key_D:     yaw += rad; break;
        case Qt::Key_Plus:  fov += 5; break;
        case Qt::Key_Minus: fov -= 5; break;
        case Qt::Key_S:
            if (e->modifiers() & Qt::ControlModifier) saveCurrentView();
            else pitch -= rad;
            break;
        default: QWidget::keyPressEvent(e); return;
    }
    update();
    emit viewChanged(yaw, pitch, fov);
}


// ===
void Viewer::dragEnterEvent(QDragEnterEvent *e) {
    if (e->mimeData()->hasUrls()) {
        e->acceptProposedAction();
    } else {
        e->ignore();
    }
}

void Viewer::dragMoveEvent(QDragMoveEvent *e) {
    if (e->mimeData()->hasUrls()) {
        e->acceptProposedAction();
    }
}

void Viewer::dropEvent(QDropEvent *e) {
    if (e->mimeData()->hasUrls()) {
        QList<QUrl> urls = e->mimeData()->urls();
        for (const QUrl &url : urls) {
            QString path = url.toLocalFile();
            if (!path.isEmpty() && (path.endsWith(".jpg") || path.endsWith(".png") || path.endsWith(".jpeg"))) {
                loadImage(path);
                break;
            }
        }
        e->acceptProposedAction();
    }
}
