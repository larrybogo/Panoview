#include <QApplication>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QFontDatabase>
#include <QIcon>
#include <QImageReader>
#include <QPixmap>
#include <QSplashScreen>
#include <QStyleFactory>
#include <QSurfaceFormat>
#include <QTimer>

#include <memory>

#include "mainwindow.h"
#include "theme.h"
#include "version.h"

// Look for the logo, icon and sample folder next to the binary, in the source
// tree, or in the share/panoview locations used by an installed package.
static QString findAsset(const QStringList &names)
{
    const QString appDir = QCoreApplication::applicationDirPath();
    QStringList roots;
    const QString env = qEnvironmentVariable("PANOVIEW_ASSETS");
    if (!env.isEmpty())
        roots << env;
    roots << appDir
          << appDir + QStringLiteral("/..")
          << appDir + QStringLiteral("/../share/panoview")
          << QStringLiteral("/usr/local/share/panoview")
          << QStringLiteral("/usr/share/panoview")
          << QStringLiteral("/opt/panoview/share/panoview");
    for (const QString &root : roots) {
        for (const QString &name : names) {
            const QString candidate = QDir(root).filePath(name);
            if (QFileInfo::exists(candidate))
                return QDir::cleanPath(candidate);
        }
    }
    return {};
}

int main(int argc, char *argv[])
{
    // The viewer shader is GLSL 3.30 core and the Viewer uses
    // QOpenGLFunctions_3_3_Core, so request a 3.3 core context explicitly.
    QSurfaceFormat surfaceFormat;
    surfaceFormat.setVersion(3, 3);
    surfaceFormat.setProfile(QSurfaceFormat::CoreProfile);
    surfaceFormat.setSwapInterval(1);
    QSurfaceFormat::setDefaultFormat(surfaceFormat);

    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("PanoView"));
    app.setOrganizationName(QStringLiteral("PANO SOFTWARE"));
    app.setApplicationVersion(panoViewVersion());
    app.setDesktopFileName(QStringLiteral("panoview"));

    const QString iconPath = findAsset({QStringLiteral("panoview.png"),
                                        QStringLiteral("assets/panoview.png")});
    QIcon icon(iconPath);
    if (icon.isNull())
        icon = QIcon(QStringLiteral(":/icons/mark.png"));
    app.setWindowIcon(icon);

    // The viewer enforces its own GPU texture budget and decodes oversized
    // panoramas at a reduced size on a worker thread. Qt's default per-image
    // allocation cap would otherwise reject legitimate large panoramas.
    QImageReader::setAllocationLimit(0);

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("PanoView — professional 360° panorama viewer"));
    parser.addHelpOption();
    parser.addVersionOption();

    QCommandLineOption fullscreenOption(
        QStringList{QStringLiteral("f"), QStringLiteral("fullscreen")},
        QStringLiteral("Start in fullscreen."));
    QCommandLineOption windowedOption(
        QStringList{QStringLiteral("w"), QStringLiteral("windowed")},
        QStringLiteral("Start in a window."));
    QCommandLineOption noSplashOption(
        QStringLiteral("no-splash"), QStringLiteral("Do not show the splash screen."));
    parser.addOption(fullscreenOption);
    parser.addOption(windowedOption);
    parser.addOption(noSplashOption);
    parser.addPositionalArgument(
        QStringLiteral("images"),
        QStringLiteral("Panorama image file(s) to open."),
        QStringLiteral("[images...]"));
    parser.process(app);

    if (parser.isSet(fullscreenOption) && parser.isSet(windowedOption)) {
        qCritical("PanoView: --fullscreen and --windowed cannot be used together.");
        return 2;
    }

    int fullscreenOverride = -1;
    if (parser.isSet(fullscreenOption))
        fullscreenOverride = 1;
    else if (parser.isSet(windowedOption))
        fullscreenOverride = 0;

    const QStringList explicitFiles = parser.positionalArguments();
    const bool showSplash = explicitFiles.isEmpty() && !parser.isSet(noSplashOption);

    // Show the splash before the heavier style/font setup and keep the main
    // window hidden until it closes, so the fullscreen window cannot cover it.
    std::unique_ptr<QSplashScreen> splash;
    if (showSplash) {
        QPixmap splashPixmap(iconPath);
        if (splashPixmap.isNull())
            splashPixmap = QPixmap(QStringLiteral(":/icons/mark.png"));
        if (!splashPixmap.isNull()) {
            splashPixmap = splashPixmap.scaled(256, 256, Qt::KeepAspectRatio,
                                               Qt::SmoothTransformation);
            splash = std::make_unique<QSplashScreen>(
                splashPixmap, Qt::WindowStaysOnTopHint | Qt::FramelessWindowHint);
            splash->show();
            QApplication::processEvents();
        }
    }

    if (QStyle *style = QStyleFactory::create(QStringLiteral("Fusion")))
        app.setStyle(style);
    app.setPalette(Theme::palette());
    app.setStyleSheet(Theme::styleSheet());

    QFont font = QFontDatabase::systemFont(QFontDatabase::GeneralFont);
    font.setPointSizeF(10.0);
    app.setFont(font);

    QStringList files = explicitFiles;
    if (files.isEmpty()) {
        const QString sampleDirectory = findAsset(
            {QStringLiteral("Sample 360 panos"), QStringLiteral("Sample 360  panos")});
        if (!sampleDirectory.isEmpty()) {
            const QDir directory(sampleDirectory);
            const QFileInfoList samples = directory.entryInfoList(
                {QStringLiteral("*.jpg"), QStringLiteral("*.jpeg"), QStringLiteral("*.png")},
                QDir::Files, QDir::Name);
            if (!samples.isEmpty())
                files << samples.first().absoluteFilePath();
        }
    }

    MainWindow window;
    const auto presentWindow = [&window, &files, fullscreenOverride]() {
        window.showWithFiles(files, fullscreenOverride);
        window.raise();
        window.activateWindow();
    };

    if (splash) {
        QTimer::singleShot(900, &app, [&splash, &presentWindow]() {
            if (splash) {
                splash->close();
                splash.reset();
            }
            presentWindow();
        });
    } else {
        presentWindow();
    }

    return app.exec();
}
