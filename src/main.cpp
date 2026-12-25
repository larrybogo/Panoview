#include <QApplication>
#include <QMainWindow>
#include <QMenuBar>
#include <QMenu>
#include <QAction>
#include <QKeySequence>
#include <QFileDialog>
#include <QStatusBar>
#include <QFileInfo>
#include <QImageReader>
#include <QPropertyAnimation>
#include <QGraphicsOpacityEffect>
#include <QSplashScreen>
#include <QPixmap>
#include <QTimer>
#include <QDir>
#include <QStringList>
#include <QSurfaceFormat>
#include <QIcon>
#include <QAbstractAnimation>
#include <functional>
#include <QToolButton>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QMessageBox>
#include "viewer.h"
#include "filmstrip.h"

// Look for the logo, icon and sample folder next to the binary, in the source
// tree, or in the share/panoview locations used by an installed package.
// Previously these were hard-coded under /opt/panoview, so a normal build or
// .deb had no splash, icon or samples.
static QString findAsset(const QStringList &names)
{
    const QString appDir = QCoreApplication::applicationDirPath();
    QStringList roots;
    const QString env = qEnvironmentVariable("PANOVIEW_ASSETS");
    if (!env.isEmpty()) roots << env;
    roots << appDir
          << appDir + "/.."
          << appDir + "/../share/panoview"
          << "/usr/local/share/panoview"
          << "/usr/share/panoview"
          << "/opt/panoview/share/panoview";
    for (const QString &root : roots) {
        for (const QString &name : names) {
            const QString candidate = QDir(root).filePath(name);
            if (QFileInfo::exists(candidate))
                return QDir::cleanPath(candidate);
        }
    }
    return {};
}

class SplashClickFilter : public QObject {
public:
    QSplashScreen *s;
    explicit SplashClickFilter(QSplashScreen *splash) : s(splash) {}
    bool eventFilter(QObject *, QEvent *e) override {
        if (e->type() == QEvent::MouseButtonPress) {
            s->close();
            return true;
        }
        return false;
    }
};

int main(int argc, char *argv[]) {
    // The viewer shader is GLSL 3.30 core and the class derives from
    // QOpenGLFunctions_3_3_Core.  Request a 3.3 core context explicitly so
    // this does not depend on the driver's default (a newer Mesa/Qt can make
    // the old default context incompatible and the GL init fails).
    QSurfaceFormat surfaceFormat;
    surfaceFormat.setVersion(3, 3);
    surfaceFormat.setProfile(QSurfaceFormat::CoreProfile);
    surfaceFormat.setSwapInterval(1);
    QSurfaceFormat::setDefaultFormat(surfaceFormat);

    QApplication app(argc, argv);
    app.setApplicationName("Panoview");
    app.setDesktopFileName("panoview");
    app.setOrganizationName("Panoview");
    app.setApplicationVersion("1.0.3");

    QIcon icon(findAsset({"panoview.png", "icons/panoview-icon.png",
                          "panoview icon.png"}));
    if (icon.isNull()) {
        icon = QIcon(":/panoview-icon");
    }
    app.setWindowIcon(icon);

    // The viewer enforces its own GPU texture budget and decodes oversized
    // panoramas at a reduced size on a worker thread. Qt's default per-image
    // allocation cap would otherwise reject legitimate large panoramas.
    QImageReader::setAllocationLimit(0);

    QMainWindow window;
    window.setWindowTitle("Panoview - 360 Image Viewer");
    window.setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
    window.setWindowState(Qt::WindowFullScreen);
    window.setAcceptDrops(true);
    window.setWindowIcon(icon);

    QSplashScreen *splash = nullptr;
    QString logo = findAsset({"panoview-logo.png", "Panoview logo.png",
                              "panoview logo.png"});
    if (!logo.isEmpty()) {
        QPixmap scaledLogo = QPixmap(logo).scaled(512, 512, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        splash = new QSplashScreen(scaledLogo, Qt::WindowStaysOnTopHint | Qt::FramelessWindowHint);
        splash->show();
        QApplication::processEvents();

        QGraphicsOpacityEffect *splashEff = new QGraphicsOpacityEffect(splash);
        splash->setGraphicsEffect(splashEff);
        splashEff->setOpacity(1.0);

        // Close the splash after one second; it is also click-to-close.
        QTimer *fadeTimer = new QTimer(splash);
        fadeTimer->setSingleShot(true);
        QObject::connect(fadeTimer, &QTimer::timeout, splash, &QSplashScreen::close);
        fadeTimer->start(1000);
        splash->installEventFilter(new SplashClickFilter(splash));
    }

    QWidget *centralWidget = new QWidget(&window);
    QVBoxLayout *mainLayout = new QVBoxLayout(centralWidget);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);
    window.setCentralWidget(centralWidget);

    Viewer *viewer = new Viewer(centralWidget);
    viewer->setAcceptDrops(true);
    // Viewer is the ONLY widget in the layout — it fills 100% of the frame.
    mainLayout->addWidget(viewer);

    // FilmStrip and topBar are absolute overlays parented to the viewer,
    // so they never reduce the viewer's drawing area (no blue/grey gap).
    FilmStrip *filmStrip = new FilmStrip(viewer);
    filmStrip->setFixedHeight(140);
    filmStrip->setAutoFillBackground(false);
    filmStrip->setStyleSheet("background: transparent;");
    filmStrip->setAttribute(Qt::WA_TranslucentBackground);
    filmStrip->setAttribute(Qt::WA_OpaquePaintEvent, false);
    filmStrip->raise();

    QWidget *topBar = new QWidget(viewer);
    topBar->setFixedHeight(36);
    QHBoxLayout *topBarLayout = new QHBoxLayout(topBar);
    topBarLayout->setContentsMargins(8, 4, 8, 4);
    topBarLayout->setSpacing(4);

    QToolButton *fileBtn = new QToolButton(topBar);
    fileBtn->setText("File");
    fileBtn->setFixedSize(60, 32);
    fileBtn->setStyleSheet("background-color: rgba(255,255,255,40); color: black; font-size: 14px; border: none; border-radius: 2px;");
    QMenu *fileMenu = new QMenu(topBar);
    QAction *openAct = fileMenu->addAction("Open Panorama...");
    openAct->setShortcut(QKeySequence::Open);
    QObject::connect(openAct, &QAction::triggered, [&]() {
        QString path = QFileDialog::getOpenFileName(&window, "Open Equirectangular Image", "", "Images (*.jpg *.jpeg *.png)");
        if (!path.isEmpty()) {
            viewer->loadImage(path);
        }
    });
    fileMenu->addSeparator();
    QAction *saveViewAct = fileMenu->addAction("Save Default View");
    saveViewAct->setShortcut(QKeySequence::Save);
    QObject::connect(saveViewAct, &QAction::triggered, viewer, &Viewer::saveCurrentView);
    fileMenu->addSeparator();
    QAction *exitAct = fileMenu->addAction("Exit");
    exitAct->setShortcut(QKeySequence::Quit);
    QObject::connect(exitAct, &QAction::triggered, &app, &QApplication::quit);
    fileBtn->setMenu(fileMenu);
    fileBtn->setPopupMode(QToolButton::InstantPopup);
    topBarLayout->addWidget(fileBtn);

    topBarLayout->addStretch();

    QToolButton *minBtn = new QToolButton(topBar);
    minBtn->setText("_");
    minBtn->setFixedSize(32, 32);
    minBtn->setStyleSheet("background-color: rgba(255,255,255,40); color: black; font-size: 14px; border: none; border-radius: 2px;");
    QObject::connect(minBtn, &QToolButton::clicked, [&]() { window.showMinimized(); });
    topBarLayout->addWidget(minBtn);

    QToolButton *maxBtn = new QToolButton(topBar);
    maxBtn->setText("□");
    maxBtn->setFixedSize(32, 32);
    maxBtn->setStyleSheet("background-color: rgba(255,255,255,40); color: black; font-size: 14px; border: none; border-radius: 2px;");
    QObject::connect(maxBtn, &QToolButton::clicked, [&]() {
        if (window.isFullScreen()) window.showNormal(); else window.showFullScreen();
    });
    topBarLayout->addWidget(maxBtn);

    QToolButton *closeBtn = new QToolButton(topBar);
    closeBtn->setText("✕");
    closeBtn->setFixedSize(32, 32);
    closeBtn->setStyleSheet("background-color: rgba(255,80,80,200); color: black; font-size: 14px; border: none; border-radius: 2px;");
    QObject::connect(closeBtn, &QToolButton::clicked, &app, &QApplication::quit);
    topBarLayout->addWidget(closeBtn);

    QToolButton *prevBtn = new QToolButton(viewer);
    prevBtn->setText("◀");
    prevBtn->setFixedSize(48, 64);
    prevBtn->setStyleSheet("background-color: rgba(0,0,0,150); color: white; font-size: 28px; border: none; border-radius: 4px;");
    prevBtn->raise();
    prevBtn->show();

    QToolButton *nextBtn = new QToolButton(viewer);
    nextBtn->setText("▶");
    nextBtn->setFixedSize(48, 64);
    nextBtn->setStyleSheet("background-color: rgba(0,0,0,150); color: white; font-size: 28px; border: none; border-radius: 4px;");
    nextBtn->raise();

    QObject::connect(prevBtn, &QToolButton::clicked, viewer, &Viewer::previousImage);
    QObject::connect(nextBtn, &QToolButton::clicked, viewer, &Viewer::nextImage);

    QGraphicsOpacityEffect *eff1 = new QGraphicsOpacityEffect(prevBtn);
    QGraphicsOpacityEffect *eff2 = new QGraphicsOpacityEffect(nextBtn);
    prevBtn->setGraphicsEffect(eff1);
    nextBtn->setGraphicsEffect(eff2);
    eff1->setOpacity(0.5);
    eff2->setOpacity(0.5);

    auto fadeTo = [&](QGraphicsOpacityEffect *eff, double target) {
        QPropertyAnimation *anim = new QPropertyAnimation(eff, "opacity");
        anim->setDuration(250);
        anim->setStartValue(eff->opacity());
        anim->setEndValue(target);
        anim->start();
    };
    auto fadeAll = [&](double target) {
        fadeTo(eff1, target);
        fadeTo(eff2, target);
    };

    class FadeFilter : public QObject {
    public:
        FadeFilter(std::function<void(double)> f, QWidget *w) : fade(f) {
            installEventFilter(w);
        }
        bool eventFilter(QObject *, QEvent *e) override {
            if (e->type() == QEvent::Enter) fade(1.0);
            else if (e->type() == QEvent::Leave) fade(0.3);
            return false;
        }
    private:
        std::function<void(double)> fade;
    };
    new FadeFilter(fadeAll, prevBtn);
    new FadeFilter(fadeAll, nextBtn);

    QStatusBar *statusBar = window.statusBar();
    statusBar->showMessage("Panoview ready");
    QObject::connect(viewer, &Viewer::notification,
        [statusBar](const QString &message) {
            statusBar->showMessage(message, 5000);
        });
    QObject::connect(viewer, &Viewer::imageLoadStarted,
        [statusBar](const QString &path) {
            statusBar->showMessage("Loading " + QFileInfo(path).fileName() + "…");
        });
    QObject::connect(viewer, &Viewer::imageLoadFailed,
        [&window](const QString &path, const QString &message) {
            QMessageBox::warning(&window, "PanoView — Could not load image",
                                 QString("%1\n\n%2").arg(path, message));
        });
    QObject::connect(viewer, &Viewer::viewChanged,
        [statusBar](double yaw, double pitch, double fov) {
            statusBar->showMessage(
                QString("Yaw: %1°  Pitch: %2°  FOV: %3°")
                    .arg(yaw * 180.0 / 3.14159265359, 0, 'f', 1)
                    .arg(pitch * 180.0 / 3.14159265359, 0, 'f', 1)
                    .arg(fov, 0, 'f', 1));
        });
    QObject::connect(viewer, &Viewer::imageLoaded,
        [&window](const QString &filename) {
            window.setWindowTitle("Panoview — " + filename);
        });

    QObject::connect(viewer, &Viewer::imageLoaded, [filmStrip](const QString &path) {
        filmStrip->addSingleImage(path);
    });
    QObject::connect(filmStrip, &FilmStrip::thumbnailClicked, viewer, &Viewer::loadImage);

    if (argc > 1) {
        viewer->loadImage(argv[1]);
    } else {
        QString sampleDir = findAsset({"Sample 360 panos", "Sample 360  panos"});
        QDir dir(sampleDir);
        if (!sampleDir.isEmpty() && dir.exists()) {
            QStringList filters;
            filters << "*.jpg" << "*.jpeg" << "*.png";
            QStringList files = dir.entryList(filters, QDir::Files, QDir::Name);
            for (const QString &file : files) {
                if (file.startsWith("Panoview logo") || file == "Panoview logo.png") continue;
                viewer->loadImage(sampleDir + "/" + file);
                statusBar->showMessage("Loaded sample: " + file);
                break;
            }
        }
    }

    auto layoutOverlays = [=, &window]() {
        int w = viewer->width();
        int h = viewer->height();
        topBar->setGeometry(0, 0, w, 36);
        topBar->raise();
        filmStrip->setGeometry(0, h - 140, w, 140);
        filmStrip->raise();
        int btnY = h / 2 - 32;
        prevBtn->move(20, btnY);
        prevBtn->raise();
        nextBtn->move(w - 68, btnY);
        nextBtn->raise();
    };

    // Reposition overlays whenever the viewer is resized.
    class ResizeRelay : public QObject {
    public:
        std::function<void()> cb;
        explicit ResizeRelay(std::function<void()> f) : cb(f) {}
        bool eventFilter(QObject *, QEvent *e) override {
            if (e->type() == QEvent::Resize || e->type() == QEvent::Show) cb();
            return false;
        }
    };
    viewer->installEventFilter(new ResizeRelay(layoutOverlays));

    QTimer::singleShot(300, layoutOverlays);
    QTimer::singleShot(600, layoutOverlays);

    window.show();
    window.raise();
    window.activateWindow();

    return app.exec();
}
