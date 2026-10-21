#pragma once
#include <QOpenGLWidget>
#include <QOpenGLFunctions_3_3_Core>
#include <QOpenGLShaderProgram>
#include <QOpenGLTexture>
#include <QImage>
#include <QPoint>
#include "viewstate.h"

class Viewer : public QOpenGLWidget, protected QOpenGLFunctions_3_3_Core {
    Q_OBJECT
public:
    explicit Viewer(QWidget *parent = nullptr);
    
    void loadImage(const QString &path);
    void previousImage();
    void nextImage();
    void setDefaultView(double y, double p, double f);
    void saveCurrentView();
    void zoomIn();
    void zoomOut();
    void dropEvent(QDropEvent *e) override;
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dragMoveEvent(QDragMoveEvent *e) override;
    
signals:
    void viewChanged(double yaw, double pitch, double fov);
    void imageLoaded(const QString &filename);

protected:
    void initializeGL() override;
    void paintGL() override;
    void resizeGL(int w, int h) override;
    
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    
private:
    QOpenGLShaderProgram *program = nullptr;
    QOpenGLTexture *texture = nullptr;
    GLuint texId = 0;
    QImage image;
    QString imagePath;
    
    double yaw = 0.0;
    double pitch = 0.0;
    double fov = 90.0;
    
    bool dragging = false;
    QPoint lastPos;
    int winWidth = 800;
    int winHeight = 600;
    
    GLuint vao, vbo, ebo;
};
