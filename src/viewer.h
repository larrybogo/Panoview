#pragma once

#include <QOpenGLWidget>
#include <QOpenGLFunctions_3_3_Core>
#include <QImage>
#include <QPoint>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QElapsedTimer>
#include <QThreadPool>
#include <QAtomicInt>
#include <QByteArray>
#include <memory>

#include "viewstate.h"
#include "imageloader.h"

class QOpenGLShaderProgram;
class QDropEvent;
class QDragEnterEvent;
class QDragMoveEvent;
class QDragLeaveEvent;
class QMouseEvent;
class QWheelEvent;
class QKeyEvent;
class QFocusEvent;
class QHideEvent;
class QShowEvent;

class Viewer : public QOpenGLWidget, protected QOpenGLFunctions_3_3_Core {
    Q_OBJECT
public:
    explicit Viewer(QWidget *parent = nullptr);
    ~Viewer() override;

    void loadImage(const QString &path);
    void previousImage();
    void nextImage();
    void setPlaylist(const QStringList &paths);
    bool removeFromNavigation(const QString &path);
    QStringList playlist() const { return m_playlist; }
    QStringList navigationImages() const { return navigationList(); }
    QString currentImagePath() const { return m_imagePath; }
    bool isLoading() const { return !m_loadingPath.isEmpty(); }
    bool isDragging() const { return m_dragging; }

    void setDefaultView(double y, double p, double f);
    void saveCurrentView();
    void resetView(bool animated = true);
    void zoomIn();
    void zoomOut();

    void setMouseSensitivity(double sensitivity);
    double mouseSensitivity() const { return m_mouseSensitivity; }
    void setInertiaEnabled(bool enabled);
    bool inertiaEnabled() const { return m_inertiaEnabled; }
    void setAutoRotate(bool enabled);
    bool autoRotate() const { return m_autoRotate; }
    void setAutoRotateSpeed(double degreesPerSecond);
    double autoRotateSpeed() const { return m_autoRotateSpeed; }
    void setAutoRotateResume(bool resume);
    bool autoRotateResume() const { return m_autoRotateResume; }

    QSize sourceResolution() const { return m_sourceSize; }
    QSize renderResolution() const { return m_renderSize; }
    int maxTextureSize() const { return m_maxTextureSize; }
    int textureLayers() const { return m_texture.layout.layers; }
    qint64 textureBytes() const { return m_texture.layout.textureBytes; }
    qint64 textureBudgetBytes() const { return m_textureBudgetBytes; }
    QString textureBudgetSource() const { return m_textureBudgetSource; }
    float anisotropy() const { return m_anisotropy; }
    QString rendererString() const { return m_renderer; }
    QString glVersionString() const { return m_glVersion; }
    double yawValue() const { return m_yaw; }
    double pitchValue() const { return m_pitch; }
    double fovValue() const { return m_fov; }
    qint64 lastLoadTimeMs() const { return m_lastTotalLoadMs; }

    void dropEvent(QDropEvent *e) override;
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dragMoveEvent(QDragMoveEvent *e) override;
    void dragLeaveEvent(QDragLeaveEvent *e) override;

signals:
    void viewChanged(double yaw, double pitch, double fov);
    void imageLoaded(const QString &filename);
    void imageLoadStarted(const QString &path);
    void imageLoadFailed(const QString &path, const QString &message);
    void notification(const QString &message);
    void autoRotateChanged(bool enabled);
    void dragActiveChanged(bool active);
    // Emitted after a drop. The viewer has already opened the first supported
    // file and set its playlist when more than one image was supplied.
    void filesDropped(const QStringList &supported, const QStringList &unsupported);
    void imageInfoChanged();

protected:
    void initializeGL() override;
    void paintGL() override;
    void resizeGL(int w, int h) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void focusOutEvent(QFocusEvent *e) override;
    void hideEvent(QHideEvent *e) override;
    void showEvent(QShowEvent *e) override;

private:
    struct TextureData {
        GLuint id = 0;
        TileLayout layout;
        QSize sourceSize;
        int imageW = 0;
        int imageH = 0;
        bool isValid() const { return id != 0; }
    };

    void requestLoad(const QString &path);
    void handleDecoded(const QString &path, const ImageLoadResult &result);
    void beginUpload();
    void uploadNextLayer();
    bool uploadTileBuffer(int layer);
    void finishUpload();
    void failUpload(const QString &reason);
    void cancelUpload();
    void releaseCurrentTexture();
    void deleteTextureId(GLuint id);
    void emitViewChanged();
    void updateAnimationTimer();
    void animationTick();
    QStringList navigationList() const;
    void noteManualNavigation();
    void stopInertia();
    void startInertia();
    void cancelResetAnimation();
    qint64 nowMs() const { return m_clock.elapsed(); }
    qint64 textureBudgetForContext();

    QOpenGLShaderProgram *m_program = nullptr;
    GLuint m_vao = 0;
    GLuint m_vbo = 0;
    GLuint m_ebo = 0;
    int m_winWidth = 800;
    int m_winHeight = 600;
    bool m_glReady = false;
    bool m_contextCreated = false;

    TextureData m_texture;
    TextureData m_uploading;
    QImage m_uploadSource;
    TileLayout m_uploadLayout;
    QSize m_uploadSourceSize;
    QString m_uploadPath;
    qint64 m_uploadDecodeMs = 0;
    int m_uploadNextLayer = 0;
    bool m_uploadActive = false;
    QByteArray m_tileBuffer;

    QTimer *m_uploadTimer = nullptr;
    QTimer *m_animTimer = nullptr;
    QThreadPool m_loaderPool;
    quint64 m_loadGeneration = 0;
    std::shared_ptr<std::atomic_bool> m_loadCancel;
    QString m_pendingLoadPath;
    QString m_loadingPath;
    QString m_imagePath;
    int m_retryCount = 0;

    QSize m_sourceSize;
    QSize m_renderSize;
    qint64 m_loadStartMs = 0;
    qint64 m_lastTotalLoadMs = 0;
    qint64 m_lastDecodeMs = 0;
    int m_maxTextureSize = 4096;
    qint64 m_textureBudgetBytes = 2LL * 1024 * 1024 * 1024;
    QString m_textureBudgetSource;
    float m_anisotropy = 1.0f;
    QString m_renderer;
    QString m_glVersion;

    double m_yaw = ViewState::kDefaultYaw;
    double m_pitch = ViewState::kDefaultPitch;
    double m_fov = ViewState::kDefaultFov;
    double m_fovTarget = ViewState::kDefaultFov;
    double m_targetYaw = ViewState::kDefaultYaw;
    double m_targetPitch = ViewState::kDefaultPitch;
    double m_targetFov = ViewState::kDefaultFov;
    bool m_resetActive = false;

    bool m_dragging = false;
    QPoint m_lastPos;
    QElapsedTimer m_moveClock;
    QElapsedTimer m_clock;
    double m_dragVelYaw = 0.0;
    double m_dragVelPitch = 0.0;
    bool m_dragMoved = false;
    bool m_inertiaEnabled = false;
    bool m_inertiaActive = false;
    double m_inertiaYaw = 0.0;
    double m_inertiaPitch = 0.0;
    bool m_autoRotate = false;
    double m_autoRotateSpeed = 6.0;
    bool m_autoRotateResume = true;
    qint64 m_autoSuppressUntil = 0;
    QElapsedTimer m_lastTick;
    double m_mouseSensitivity = 1.0;

    QStringList m_playlist;
};
