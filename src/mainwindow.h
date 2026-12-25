#pragma once

#include <QMainWindow>
#include <QPoint>
#include <QStringList>

#include "preferencesdialog.h"
#include "updater.h"

class Viewer;
class FilmStrip;
class TopBar;
class InfoPanel;
class QToolButton;
class QAction;
class QLabel;
class QTimer;
class QFrame;
class QWidget;
class QStatusBar;
class QHBoxLayout;
class QCloseEvent;
class QResizeEvent;
class QEvent;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    // fullscreenOverride: -1 use preference, 0 windowed, 1 fullscreen
    void showWithFiles(const QStringList &files, int fullscreenOverride = -1);
    void openFiles(const QStringList &paths);

protected:
    void resizeEvent(QResizeEvent *event) override;
    void changeEvent(QEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

private:
    void buildUi();
    void buildMenus();
    void connectSignals();

    void positionOverlays();
    void applyViewerPreferences();
    void applyFilmstripVisibility();
    void applyAdvancedInfoVisibility();
    void updateStatusHint();
    void updateTitleAndStatus();
    void updateEmptyState();
    void updateInfoPanel();
    void updateNavigation();
    void updateAutoRotateUi();
    void updateFullscreenUi();
    void toggleFullscreen();

    void startActivityPolling();
    void stopActivityPolling();
    void showTopBar();
    void restartIdleTimer();
    void hideTopBarIfIdle();
    void pollActivity();

    void setBaseStatus(const QString &message);
    void notify(const QString &message, int timeoutMs = 5000);

    void openFileDialog();
    void showPreferences();
    void showAbout();
    void showShortcuts();
    void showUnsupportedFiles(const QStringList &paths);
    void removeCarouselImage(const QString &path);

    void checkForUpdates();
    void startUpdateDownload(const UpdateInfo &info);
    void onUpdateCheckFinished(const UpdateInfo &info, const QString &error);
    void onUpdateDownloadFinished(const QString &filePath, const QString &error);
    void installDownloadedUpdate(const QString &path);
    void setUpdateBusy(bool checking, bool downloading);
    void showUpdateError(const QString &title, const QString &message);

    void onImageLoadStarted(const QString &path);
    void onImageLoaded(const QString &path);
    void onImageLoadFailed(const QString &path, const QString &message);
    void onFilesDropped(const QStringList &supported, const QStringList &unsupported);
    void onDragActiveChanged(bool active);
    void onAutoRotateChanged(bool enabled);

    void setFilmstripVisible(bool visible, bool persist);
    void setAdvancedInfoVisible(bool visible, bool persist);

    Viewer *m_viewer = nullptr;
    FilmStrip *m_filmStrip = nullptr;
    TopBar *m_topBar = nullptr;
    InfoPanel *m_infoPanel = nullptr;
    QWidget *m_emptyState = nullptr;
    QLabel *m_emptyTitle = nullptr;
    QLabel *m_emptySubtitle = nullptr;
    QFrame *m_dropOverlay = nullptr;
    QHBoxLayout *m_menuLayout = nullptr;

    QToolButton *m_prevButton = nullptr;
    QToolButton *m_nextButton = nullptr;
    QToolButton *m_updateButton = nullptr;
    QToolButton *m_autoRotateButton = nullptr;
    QToolButton *m_fullscreenButton = nullptr;
    QToolButton *m_minimizeButton = nullptr;
    QToolButton *m_maximizeButton = nullptr;
    QToolButton *m_closeButton = nullptr;
    QWidget *m_windowControls = nullptr;
    QLabel *m_versionLabel = nullptr;
    QLabel *m_statusHint = nullptr;
    QStatusBar *m_statusBar = nullptr;

    QAction *m_openAction = nullptr;
    QAction *m_saveViewAction = nullptr;
    QAction *m_exitAction = nullptr;
    QAction *m_autoRotateAction = nullptr;
    QAction *m_resetAction = nullptr;
    QAction *m_zoomInAction = nullptr;
    QAction *m_zoomOutAction = nullptr;
    QAction *m_filmstripAction = nullptr;
    QAction *m_infoAction = nullptr;
    QAction *m_fullscreenAction = nullptr;
    QAction *m_exitFullscreenAction = nullptr;
    QAction *m_preferencesAction = nullptr;
    QAction *m_checkUpdatesAction = nullptr;
    QAction *m_aboutAction = nullptr;
    QAction *m_shortcutsAction = nullptr;

    UpdateChecker *m_updater = nullptr;
    QTimer *m_idleTimer = nullptr;
    QTimer *m_activityTimer = nullptr;
    QTimer *m_statusTimer = nullptr;

    ViewerPreferences m_preferences;
    UpdateInfo m_updateInfo;

    QString m_baseStatus;
    QString m_loadingPath;
    bool m_statusTransient = false;
    bool m_topBarAutoHidden = false;
    bool m_layingOut = false;
    bool m_wasFullScreen = false;
    bool m_showAdvancedInfo = false;
    bool m_updateChecking = false;
    bool m_updateDownloading = false;
    bool m_installing = false;
    QPoint m_lastCursorPos;
};
