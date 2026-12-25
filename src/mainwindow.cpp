#include "mainwindow.h"

#include "filmstrip.h"
#include "imageloader.h"
#include "theme.h"
#include "updater.h"
#include "version.h"
#include "viewer.h"

#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QCursor>
#include <QDesktopServices>
#include <QDir>
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontMetrics>
#include <QFrame>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QLabel>
#include <QList>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPixmap>
#include <QPushButton>
#include <QResizeEvent>
#include <QScreen>
#include <QSettings>
#include <QSignalBlocker>
#include <QStandardPaths>
#include <QStatusBar>
#include <QStyle>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>

namespace {

// A drop-in QLabel that elides its text in the middle when the geometry is
// narrower than the full title. The top bar uses it for the centred image name.
class ElidedLabel : public QLabel {
public:
    explicit ElidedLabel(QWidget *parent = nullptr) : QLabel(parent)
    {
        setAlignment(Qt::AlignCenter);
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
    }

    void setFullText(const QString &text)
    {
        m_fullText = text;
        updateElision();
    }

    QString fullText() const { return m_fullText; }

    QSize sizeHint() const override
    {
        const QFontMetrics metrics(font());
        return QSize(qMin(metrics.horizontalAdvance(m_fullText) + 8, 800), metrics.height());
    }

protected:
    void resizeEvent(QResizeEvent *event) override
    {
        QLabel::resizeEvent(event);
        updateElision();
    }

    void changeEvent(QEvent *event) override
    {
        QLabel::changeEvent(event);
        if (event->type() == QEvent::FontChange)
            updateElision();
    }

private:
    void updateElision()
    {
        if (m_fullText.isEmpty()) {
            if (!text().isEmpty())
                clear();
            return;
        }
        const QString elided = fontMetrics().elidedText(m_fullText, Qt::ElideMiddle, qMax(0, width()));
        if (text() != elided)
            setText(elided);
    }

    QString m_fullText;
};

} // namespace

// 54px family-style header. The left group holds the brand and menus, the
// right group the viewer controls, and the title is centred between them.
class TopBar : public QWidget {
public:
    explicit TopBar(QWidget *parent = nullptr) : QWidget(parent)
    {
        setObjectName(QStringLiteral("topBar"));
        setAttribute(Qt::WA_StyledBackground, true);
        setFocusPolicy(Qt::NoFocus);
        setFixedHeight(54);

        m_root = new QHBoxLayout(this);
        m_root->setContentsMargins(18, 0, 15, 0);
        m_root->setSpacing(0);

        m_left = new QWidget(this);
        m_left->setAttribute(Qt::WA_TranslucentBackground, true);
        m_leftLayout = new QHBoxLayout(m_left);
        m_leftLayout->setContentsMargins(0, 0, 0, 0);
        m_leftLayout->setSpacing(14);

        m_right = new QWidget(this);
        m_right->setAttribute(Qt::WA_TranslucentBackground, true);
        m_rightLayout = new QHBoxLayout(m_right);
        m_rightLayout->setContentsMargins(0, 0, 0, 0);
        m_rightLayout->setSpacing(12);

        m_root->addWidget(m_left, 0, Qt::AlignVCenter);
        m_root->addStretch(1);
        m_root->addWidget(m_right, 0, Qt::AlignVCenter);

        m_title = new ElidedLabel(this);
        m_title->setObjectName(QStringLiteral("titleLabel"));
        m_title->setFixedHeight(22);
        m_title->hide();
    }

    QHBoxLayout *leftLayout() const { return m_leftLayout; }
    QHBoxLayout *rightLayout() const { return m_rightLayout; }

    void setTitle(const QString &text)
    {
        m_title->setFullText(text);
        m_title->setToolTip(text);
        positionTitle();
    }

    void refreshTitlePosition() { positionTitle(); }

protected:
    void resizeEvent(QResizeEvent *event) override
    {
        QWidget::resizeEvent(event);
        positionTitle();
    }

private:
    void positionTitle()
    {
        if (!m_root)
            return;
        m_root->activate();
        const int leftEdge = m_left->geometry().right() + 14;
        const int rightEdge = m_right->geometry().left() - 14;
        const int available = rightEdge - leftEdge;
        if (available < 80 || m_title->fullText().isEmpty()) {
            m_title->hide();
            return;
        }
        const QFontMetrics metrics(m_title->font());
        const int natural = metrics.horizontalAdvance(m_title->fullText()) + 8;
        const int titleWidth = qMin(natural, available);
        int x = width() / 2 - titleWidth / 2;
        x = qBound(leftEdge, x, rightEdge - titleWidth);
        m_title->setGeometry(x, (height() - m_title->height()) / 2, titleWidth, m_title->height());
        m_title->show();
        m_title->raise();
    }

    QWidget *m_left = nullptr;
    QWidget *m_right = nullptr;
    QHBoxLayout *m_leftLayout = nullptr;
    QHBoxLayout *m_rightLayout = nullptr;
    QHBoxLayout *m_root = nullptr;
    ElidedLabel *m_title = nullptr;
};

// Optional technical panel. It mirrors the information that used to be pushed
// into the status bar, but only appears when the user asks for it.
class InfoPanel : public QFrame {
public:
    explicit InfoPanel(QWidget *parent = nullptr) : QFrame(parent)
    {
        setObjectName(QStringLiteral("infoPanel"));
        setAttribute(Qt::WA_StyledBackground, true);
        setFocusPolicy(Qt::NoFocus);
        setFixedWidth(320);

        auto *root = new QVBoxLayout(this);
        root->setContentsMargins(14, 12, 14, 12);
        root->setSpacing(8);

        auto *title = new QLabel(tr("ADVANCED INFORMATION"), this);
        title->setObjectName(QStringLiteral("infoTitle"));
        root->addWidget(title);

        auto *grid = new QGridLayout;
        grid->setContentsMargins(0, 0, 0, 0);
        grid->setHorizontalSpacing(12);
        grid->setVerticalSpacing(5);
        grid->setColumnStretch(1, 1);
        root->addLayout(grid);

        auto addRow = [this, grid](const QString &key) {
            const int row = grid->rowCount();
            auto *keyLabel = new QLabel(key, this);
            keyLabel->setObjectName(QStringLiteral("infoKey"));
            auto *valueLabel = new QLabel(QStringLiteral("—"), this);
            valueLabel->setObjectName(QStringLiteral("infoValue"));
            valueLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
            grid->addWidget(keyLabel, row, 0, Qt::AlignTop);
            grid->addWidget(valueLabel, row, 1, Qt::AlignTop);
            return valueLabel;
        };

        m_yaw = addRow(tr("Yaw"));
        m_pitch = addRow(tr("Pitch"));
        m_fov = addRow(tr("FOV"));
        m_source = addRow(tr("Source"));
        m_render = addRow(tr("Render"));
        m_texture = addRow(tr("Texture"));
        m_gpu = addRow(tr("GPU limit"));
        m_budget = addRow(tr("Budget"));
        m_filter = addRow(tr("Filtering"));
        m_load = addRow(tr("Load time"));
        m_renderer = addRow(tr("Renderer"));
        m_path = addRow(tr("File"));
    }

    void refresh(const Viewer *viewer)
    {
        if (!viewer)
            return;

        const double radiansToDegrees = 180.0 / 3.14159265358979323846;
        m_yaw->setText(QStringLiteral("%1°").arg(viewer->yawValue() * radiansToDegrees, 0, 'f', 1));
        m_pitch->setText(QStringLiteral("%1°").arg(viewer->pitchValue() * radiansToDegrees, 0, 'f', 1));
        m_fov->setText(QStringLiteral("%1°").arg(viewer->fovValue(), 0, 'f', 1));

        auto sizeText = [](const QSize &size) {
            return size.isValid() ? QStringLiteral("%1 × %2").arg(size.width()).arg(size.height())
                                  : QStringLiteral("—");
        };
        m_source->setText(sizeText(viewer->sourceResolution()));
        m_render->setText(sizeText(viewer->renderResolution()));

        if (viewer->textureLayers() > 0) {
            m_texture->setText(QStringLiteral("%1 layers · %2 MB")
                                   .arg(viewer->textureLayers())
                                   .arg(viewer->textureBytes() / (1024.0 * 1024.0), 0, 'f', 1));
        } else {
            m_texture->setText(QStringLiteral("—"));
        }

        m_gpu->setText(QStringLiteral("%1 px · %2× anisotropy")
                           .arg(viewer->maxTextureSize())
                           .arg(viewer->anisotropy(), 0, 'f', 1));
        m_budget->setText(QStringLiteral("%1 MB")
                              .arg(viewer->textureBudgetBytes() / (1024.0 * 1024.0), 0, 'f', 0));
        m_budget->setToolTip(tr("Texture budget source: %1 (override with PANOVIEW_TEXTURE_BUDGET_MB)")
                                 .arg(viewer->textureBudgetSource()));
        m_filter->setText(viewer->anisotropy() > 1.0f ? tr("Mipmapped + anisotropic") : tr("Mipmapped"));
        m_load->setText(viewer->lastLoadTimeMs() > 0
                            ? QStringLiteral("%1 ms").arg(viewer->lastLoadTimeMs())
                            : QStringLiteral("—"));

        const QString renderer = viewer->rendererString().isEmpty()
                                     ? QString()
                                     : QStringLiteral("%1 · %2")
                                           .arg(viewer->glVersionString(), viewer->rendererString());
        m_renderer->setText(renderer.isEmpty()
                                ? QStringLiteral("—")
                                : QFontMetrics(m_renderer->font()).elidedText(renderer, Qt::ElideMiddle, 215));
        m_renderer->setToolTip(renderer);

        const QString path = viewer->currentImagePath();
        m_path->setText(path.isEmpty()
                            ? QStringLiteral("—")
                            : QFontMetrics(m_path->font()).elidedText(path, Qt::ElideMiddle, 220));
        m_path->setToolTip(path);
    }

private:
    QLabel *m_yaw = nullptr;
    QLabel *m_pitch = nullptr;
    QLabel *m_fov = nullptr;
    QLabel *m_source = nullptr;
    QLabel *m_render = nullptr;
    QLabel *m_texture = nullptr;
    QLabel *m_gpu = nullptr;
    QLabel *m_budget = nullptr;
    QLabel *m_filter = nullptr;
    QLabel *m_load = nullptr;
    QLabel *m_renderer = nullptr;
    QLabel *m_path = nullptr;
};

namespace {

QToolButton *makeMenuButton(const QString &text, QMenu *menu, QWidget *parent)
{
    auto *button = new QToolButton(parent);
    button->setObjectName(QStringLiteral("topMenuButton"));
    button->setText(text);
    button->setMenu(menu);
    button->setPopupMode(QToolButton::InstantPopup);
    button->setToolButtonStyle(Qt::ToolButtonTextOnly);
    button->setFocusPolicy(Qt::NoFocus);
    button->setCursor(Qt::PointingHandCursor);
    button->setAccessibleName(text);
    return button;
}

enum class UpdateDialogChoice {
    Cancel,
    Download,
    OpenReleasePage
};

// The stock QMessageBox sizes itself too narrowly for three long-named
// actions, clipping the labels. A small dedicated dialog keeps the family
// styling and leaves room for the release notes.
class UpdateDialog : public QDialog {
public:
    explicit UpdateDialog(const UpdateInfo &info, QWidget *parent = nullptr)
        : QDialog(parent)
    {
        setObjectName(QStringLiteral("updateDialog"));
        setWindowTitle(tr("PanoView update available"));
        setModal(true);
        setMinimumWidth(620);

        auto *root = new QVBoxLayout(this);
        root->setContentsMargins(20, 18, 20, 18);
        root->setSpacing(12);

        auto *heading = new QHBoxLayout;
        heading->setSpacing(12);
        auto *mark = new QLabel(this);
        mark->setPixmap(QPixmap(QStringLiteral(":/icons/mark.png"))
                            .scaled(48, 48, Qt::KeepAspectRatio, Qt::SmoothTransformation));
        mark->setAlignment(Qt::AlignTop);
        heading->addWidget(mark, 0, Qt::AlignTop);

        auto *headingText = new QVBoxLayout;
        headingText->setSpacing(2);
        auto *title = new QLabel(tr("PanoView %1 is available").arg(info.latestVersion), this);
        title->setObjectName(QStringLiteral("dialogTitle"));
        auto *subtitle = new QLabel(tr("You are running version %1").arg(info.currentVersion), this);
        subtitle->setObjectName(QStringLiteral("dialogSubtitle"));
        headingText->addWidget(title);
        headingText->addWidget(subtitle);
        heading->addLayout(headingText, 1);
        root->addLayout(heading);

        QString package = tr("Package: %1").arg(info.assetName);
        if (info.assetSize > 0)
            package += tr(" (%1 MB)").arg(info.assetSize / (1024.0 * 1024.0), 0, 'f', 1);
        auto *packageLabel = new QLabel(package, this);
        packageLabel->setObjectName(QStringLiteral("prefHint"));
        packageLabel->setWordWrap(true);
        root->addWidget(packageLabel);

        auto *notes = new QPlainTextEdit(this);
        notes->setReadOnly(true);
        notes->setPlainText(info.releaseNotes.isEmpty() ? tr("No release notes were provided.")
                                                         : info.releaseNotes);
        notes->setMinimumHeight(150);
        root->addWidget(notes, 1);

        auto *buttons = new QHBoxLayout;
        buttons->setSpacing(8);
        auto *open = new QPushButton(tr("Open Release Page"), this);
        auto *cancel = new QPushButton(tr("Cancel"), this);
        auto *download = new QPushButton(tr("Download && Install"), this);
        open->setAutoDefault(false);
        cancel->setAutoDefault(false);
        download->setDefault(true);
        download->setProperty("primary", true);
        download->style()->unpolish(download);
        download->style()->polish(download);
        buttons->addWidget(open);
        buttons->addStretch(1);
        buttons->addWidget(cancel);
        buttons->addWidget(download);
        root->addLayout(buttons);

        connect(open, &QPushButton::clicked, this, [this]() {
            m_choice = UpdateDialogChoice::OpenReleasePage;
            accept();
        });
        connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
        connect(download, &QPushButton::clicked, this, [this]() {
            m_choice = UpdateDialogChoice::Download;
            accept();
        });

        resize(640, 440);
    }

    UpdateDialogChoice choice() const { return m_choice; }

private:
    UpdateDialogChoice m_choice = UpdateDialogChoice::Cancel;
};

} // namespace

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent)
{
    setMinimumSize(640, 400);
    m_preferences = ViewerPreferences::load();
    QSettings settings;
    m_showAdvancedInfo = settings.value(QStringLiteral("view/advancedInfo"), false).toBool();

    m_updater = new UpdateChecker(this);

    m_idleTimer = new QTimer(this);
    m_idleTimer->setSingleShot(true);
    m_idleTimer->setInterval(3000);
    connect(m_idleTimer, &QTimer::timeout, this, &MainWindow::hideTopBarIfIdle);

    m_activityTimer = new QTimer(this);
    m_activityTimer->setInterval(200);
    connect(m_activityTimer, &QTimer::timeout, this, &MainWindow::pollActivity);

    m_statusTimer = new QTimer(this);
    m_statusTimer->setSingleShot(true);
    connect(m_statusTimer, &QTimer::timeout, this, [this]() {
        m_statusTransient = false;
        if (m_statusBar)
            m_statusBar->showMessage(m_baseStatus);
    });

    buildUi();
    buildMenus();
    connectSignals();

    m_wasFullScreen = isFullScreen();
    applyViewerPreferences();
    applyFilmstripVisibility();
    applyAdvancedInfoVisibility();
    updateTitleAndStatus();
    updateEmptyState();
    updateNavigation();
    updateAutoRotateUi();
    updateFullscreenUi();
    updateStatusHint();

    m_lastCursorPos = QCursor::pos();
}

MainWindow::~MainWindow() = default;

void MainWindow::buildUi()
{
    m_viewer = new Viewer(this);
    m_viewer->setFocusPolicy(Qt::StrongFocus);
    setCentralWidget(m_viewer);
    m_viewer->installEventFilter(this);

    m_topBar = new TopBar(m_viewer);

    auto *brand = new QWidget(m_topBar);
    brand->setAttribute(Qt::WA_TranslucentBackground, true);
    auto *brandLayout = new QHBoxLayout(brand);
    brandLayout->setContentsMargins(0, 0, 0, 0);
    brandLayout->setSpacing(10);

    auto *mark = new QLabel(brand);
    mark->setObjectName(QStringLiteral("brandMark"));
    QPixmap capture(QStringLiteral(":/icons/capture.png"));
    if (!capture.isNull())
        capture.setDevicePixelRatio(capture.width() / 54.0);
    mark->setPixmap(capture);
    mark->setFixedSize(54, 26);
    mark->setAlignment(Qt::AlignCenter);
    mark->setAttribute(Qt::WA_TransparentForMouseEvents, true);

    auto *brandText = new QLabel(QStringLiteral("PanoView"), brand);
    brandText->setObjectName(QStringLiteral("brandTitle"));
    brandText->setAlignment(Qt::AlignVCenter | Qt::AlignLeft);
    brandText->setAttribute(Qt::WA_TransparentForMouseEvents, true);

    brandLayout->addWidget(mark, 0, Qt::AlignVCenter);
    brandLayout->addWidget(brandText, 0, Qt::AlignVCenter);
    m_topBar->leftLayout()->addWidget(brand, 0, Qt::AlignVCenter);

    auto *separator = new QFrame(m_topBar);
    separator->setObjectName(QStringLiteral("topSeparator"));
    separator->setFixedSize(1, 26);
    m_topBar->leftLayout()->addWidget(separator, 0, Qt::AlignVCenter);

    auto *menuGroup = new QWidget(m_topBar);
    menuGroup->setAttribute(Qt::WA_TranslucentBackground, true);
    m_menuLayout = new QHBoxLayout(menuGroup);
    m_menuLayout->setContentsMargins(0, 0, 0, 0);
    m_menuLayout->setSpacing(1);
    m_topBar->leftLayout()->addWidget(menuGroup, 0, Qt::AlignVCenter);

    m_autoRotateButton = new QToolButton(m_topBar);
    m_autoRotateButton->setObjectName(QStringLiteral("iconButton"));
    m_autoRotateButton->setIcon(Theme::icon(QStringLiteral("play")));
    m_autoRotateButton->setIconSize(QSize(20, 20));
    m_autoRotateButton->setFixedSize(32, 32);
    m_autoRotateButton->setToolTip(tr("Start auto-rotation (Space)"));
    m_autoRotateButton->setAccessibleName(tr("Toggle auto-rotation"));
    m_autoRotateButton->setFocusPolicy(Qt::NoFocus);
    m_autoRotateButton->setCursor(Qt::PointingHandCursor);
    connect(m_autoRotateButton, &QToolButton::clicked, this, [this]() {
        m_viewer->setAutoRotate(!m_viewer->autoRotate());
    });
    m_topBar->rightLayout()->addWidget(m_autoRotateButton, 0, Qt::AlignVCenter);

    m_fullscreenButton = new QToolButton(m_topBar);
    m_fullscreenButton->setObjectName(QStringLiteral("iconButton"));
    m_fullscreenButton->setIcon(Theme::icon(QStringLiteral("expand")));
    m_fullscreenButton->setIconSize(QSize(19, 19));
    m_fullscreenButton->setFixedSize(32, 32);
    m_fullscreenButton->setToolTip(tr("Enter fullscreen (F11)"));
    m_fullscreenButton->setAccessibleName(tr("Toggle fullscreen"));
    m_fullscreenButton->setFocusPolicy(Qt::NoFocus);
    m_fullscreenButton->setCursor(Qt::PointingHandCursor);
    connect(m_fullscreenButton, &QToolButton::clicked, this, &MainWindow::toggleFullscreen);
    m_topBar->rightLayout()->addWidget(m_fullscreenButton, 0, Qt::AlignVCenter);

    m_updateButton = new QToolButton(m_topBar);
    m_updateButton->setObjectName(QStringLiteral("outlineButton"));
    m_updateButton->setText(tr("Update"));
    m_updateButton->setIcon(Theme::icon(QStringLiteral("export")));
    m_updateButton->setIconSize(QSize(16, 16));
    m_updateButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_updateButton->setFixedHeight(32);
    m_updateButton->setMinimumWidth(108);
    m_updateButton->setToolTip(tr("Check for updates"));
    m_updateButton->setAccessibleName(tr("Check for updates"));
    m_updateButton->setFocusPolicy(Qt::NoFocus);
    m_updateButton->setCursor(Qt::PointingHandCursor);
    connect(m_updateButton, &QToolButton::clicked, this, &MainWindow::checkForUpdates);
    m_topBar->rightLayout()->addWidget(m_updateButton, 0, Qt::AlignVCenter);

    m_versionLabel = new QLabel(QStringLiteral("v") + panoViewVersion(), m_topBar);
    m_versionLabel->setObjectName(QStringLiteral("versionLabel"));
    m_versionLabel->setToolTip(tr("PanoView %1").arg(panoViewVersion()));
    m_versionLabel->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    m_topBar->rightLayout()->addWidget(m_versionLabel, 0, Qt::AlignVCenter);

    auto *windowControls = new QWidget(m_topBar);
    m_windowControls = windowControls;
    windowControls->setAttribute(Qt::WA_TranslucentBackground, true);
    auto *windowLayout = new QHBoxLayout(windowControls);
    windowLayout->setContentsMargins(0, 0, 0, 0);
    windowLayout->setSpacing(4);

    auto addWindowButton = [windowControls, windowLayout](const QString &iconName,
                                                          const QString &objectName) {
        auto *button = new QToolButton(windowControls);
        button->setObjectName(objectName);
        button->setIcon(Theme::icon(iconName));
        button->setIconSize(QSize(16, 16));
        button->setFixedSize(32, 32);
        button->setFocusPolicy(Qt::NoFocus);
        button->setCursor(Qt::PointingHandCursor);
        windowLayout->addWidget(button, 0, Qt::AlignVCenter);
        return button;
    };

    m_minimizeButton = addWindowButton(QStringLiteral("minimize"), QStringLiteral("iconButton"));
    m_minimizeButton->setToolTip(tr("Minimize"));
    m_minimizeButton->setAccessibleName(tr("Minimize window"));
    connect(m_minimizeButton, &QToolButton::clicked, this, &QWidget::showMinimized);

    m_maximizeButton = addWindowButton(QStringLiteral("maximize"), QStringLiteral("iconButton"));
    m_maximizeButton->setToolTip(tr("Maximize"));
    m_maximizeButton->setAccessibleName(tr("Maximize window"));
    connect(m_maximizeButton, &QToolButton::clicked, this, [this]() {
        if (isFullScreen())
            toggleFullscreen();
        else if (isMaximized())
            showNormal();
        else
            showMaximized();
    });

    m_closeButton = addWindowButton(QStringLiteral("close"), QStringLiteral("closeButton"));
    m_closeButton->setToolTip(tr("Close PanoView"));
    m_closeButton->setAccessibleName(tr("Close PanoView"));
    connect(m_closeButton, &QToolButton::clicked, this, [this]() { close(); });

    m_topBar->rightLayout()->addWidget(windowControls, 0, Qt::AlignVCenter);

    m_topBar->setTitle(tr("No panorama"));
    m_topBar->raise();

    m_filmStrip = new FilmStrip(m_viewer);
    m_filmStrip->hide();

    m_prevButton = new QToolButton(m_viewer);
    m_prevButton->setObjectName(QStringLiteral("navButton"));
    m_prevButton->setIcon(Theme::icon(QStringLiteral("left")));
    m_prevButton->setIconSize(QSize(22, 22));
    m_prevButton->setFixedSize(43, 64);
    m_prevButton->setToolTip(tr("Previous panorama (PageUp)"));
    m_prevButton->setAccessibleName(tr("Previous panorama"));
    m_prevButton->setFocusPolicy(Qt::NoFocus);
    m_prevButton->setCursor(Qt::PointingHandCursor);
    connect(m_prevButton, &QToolButton::clicked, m_viewer, &Viewer::previousImage);
    m_prevButton->hide();

    m_nextButton = new QToolButton(m_viewer);
    m_nextButton->setObjectName(QStringLiteral("navButton"));
    m_nextButton->setIcon(Theme::icon(QStringLiteral("right")));
    m_nextButton->setIconSize(QSize(22, 22));
    m_nextButton->setFixedSize(43, 64);
    m_nextButton->setToolTip(tr("Next panorama (PageDown)"));
    m_nextButton->setAccessibleName(tr("Next panorama"));
    m_nextButton->setFocusPolicy(Qt::NoFocus);
    m_nextButton->setCursor(Qt::PointingHandCursor);
    connect(m_nextButton, &QToolButton::clicked, m_viewer, &Viewer::nextImage);
    m_nextButton->hide();

    m_infoPanel = new InfoPanel(m_viewer);
    m_infoPanel->hide();

    m_emptyState = new QWidget(m_viewer);
    m_emptyState->setObjectName(QStringLiteral("emptyState"));
    m_emptyState->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    auto *emptyLayout = new QVBoxLayout(m_emptyState);
    emptyLayout->setContentsMargins(24, 24, 24, 24);
    emptyLayout->setSpacing(8);

    auto *emptyMark = new QLabel(m_emptyState);
    emptyMark->setPixmap(QPixmap(QStringLiteral(":/icons/mark.png"))
                             .scaled(96, 96, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    emptyMark->setAlignment(Qt::AlignCenter);
    emptyMark->setAttribute(Qt::WA_TransparentForMouseEvents, true);

    m_emptyTitle = new QLabel(tr("Drop a panorama to begin"), m_emptyState);
    m_emptyTitle->setObjectName(QStringLiteral("emptyTitle"));
    m_emptyTitle->setAlignment(Qt::AlignCenter);
    m_emptyTitle->setAttribute(Qt::WA_TransparentForMouseEvents, true);

    m_emptySubtitle = new QLabel(
        tr("Open a JPG, PNG, TIFF, WebP or BMP file, or drop one here (Ctrl+O)."), m_emptyState);
    m_emptySubtitle->setObjectName(QStringLiteral("emptySubtitle"));
    m_emptySubtitle->setAlignment(Qt::AlignCenter);
    m_emptySubtitle->setAttribute(Qt::WA_TransparentForMouseEvents, true);

    emptyLayout->addStretch(1);
    emptyLayout->addWidget(emptyMark, 0, Qt::AlignHCenter);
    emptyLayout->addWidget(m_emptyTitle, 0, Qt::AlignHCenter);
    emptyLayout->addWidget(m_emptySubtitle, 0, Qt::AlignHCenter);
    emptyLayout->addStretch(1);

    m_dropOverlay = new QFrame(m_viewer);
    m_dropOverlay->setObjectName(QStringLiteral("dropOverlay"));
    m_dropOverlay->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    auto *dropLayout = new QVBoxLayout(m_dropOverlay);
    dropLayout->setContentsMargins(32, 32, 32, 32);
    dropLayout->setSpacing(10);

    auto *dropMark = new QLabel(m_dropOverlay);
    dropMark->setPixmap(QPixmap(QStringLiteral(":/icons/mark.png"))
                            .scaled(72, 72, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    dropMark->setAlignment(Qt::AlignCenter);
    dropMark->setAttribute(Qt::WA_TransparentForMouseEvents, true);

    auto *dropTitle = new QLabel(tr("Drop to open panorama(s)"), m_dropOverlay);
    dropTitle->setObjectName(QStringLiteral("dropTitle"));
    dropTitle->setAlignment(Qt::AlignCenter);
    dropTitle->setAttribute(Qt::WA_TransparentForMouseEvents, true);

    auto *dropSubtitle = new QLabel(tr("JPG, PNG, TIFF, WebP or BMP"), m_dropOverlay);
    dropSubtitle->setObjectName(QStringLiteral("dropSubtitle"));
    dropSubtitle->setAlignment(Qt::AlignCenter);
    dropSubtitle->setAttribute(Qt::WA_TransparentForMouseEvents, true);

    dropLayout->addStretch(1);
    dropLayout->addWidget(dropMark, 0, Qt::AlignHCenter);
    dropLayout->addWidget(dropTitle, 0, Qt::AlignHCenter);
    dropLayout->addWidget(dropSubtitle, 0, Qt::AlignHCenter);
    dropLayout->addStretch(1);
    m_dropOverlay->hide();

    m_statusBar = statusBar();
    m_statusBar->setSizeGripEnabled(false);
    m_statusBar->setFixedHeight(34);
    m_statusHint = new QLabel(tr("Drag to look · Scroll to zoom"), m_statusBar);
    m_statusHint->setObjectName(QStringLiteral("statusHint"));
    m_statusBar->addPermanentWidget(m_statusHint);
    m_statusHint->hide();

    m_statusBar->showMessage(tr("No panorama open"));
}

void MainWindow::buildMenus()
{
    QMenu *fileMenu = new QMenu(tr("File"), this);
    m_openAction = fileMenu->addAction(tr("Open Panorama…"));
    m_openAction->setShortcut(QKeySequence::Open);
    connect(m_openAction, &QAction::triggered, this, &MainWindow::openFileDialog);
    m_saveViewAction = fileMenu->addAction(tr("Save Default View"));
    m_saveViewAction->setShortcut(QKeySequence::Save);
    connect(m_saveViewAction, &QAction::triggered, m_viewer, &Viewer::saveCurrentView);
    fileMenu->addSeparator();
    m_exitAction = fileMenu->addAction(tr("Exit"));
    m_exitAction->setShortcut(QKeySequence::Quit);
    connect(m_exitAction, &QAction::triggered, this, &QWidget::close);

    QMenu *viewMenu = new QMenu(tr("View"), this);
    m_autoRotateAction = viewMenu->addAction(tr("Auto-rotate"));
    m_autoRotateAction->setCheckable(true);
    m_autoRotateAction->setShortcut(QKeySequence(Qt::Key_Space));
    connect(m_autoRotateAction, &QAction::toggled, m_viewer, &Viewer::setAutoRotate);

    m_resetAction = viewMenu->addAction(tr("Reset View"));
    m_resetAction->setShortcut(QKeySequence(Qt::Key_R));
    connect(m_resetAction, &QAction::triggered, this, [this]() { m_viewer->resetView(true); });

    viewMenu->addSeparator();
    m_zoomInAction = viewMenu->addAction(tr("Zoom In"));
    m_zoomInAction->setShortcuts(QList<QKeySequence>{QKeySequence(Qt::Key_Plus), QKeySequence(Qt::Key_Equal)});
    connect(m_zoomInAction, &QAction::triggered, m_viewer, &Viewer::zoomIn);
    m_zoomOutAction = viewMenu->addAction(tr("Zoom Out"));
    m_zoomOutAction->setShortcuts(
        QList<QKeySequence>{QKeySequence(Qt::Key_Minus), QKeySequence(Qt::Key_Underscore)});
    connect(m_zoomOutAction, &QAction::triggered, m_viewer, &Viewer::zoomOut);

    viewMenu->addSeparator();
    m_filmstripAction = viewMenu->addAction(tr("Show Filmstrip"));
    m_filmstripAction->setCheckable(true);
    m_filmstripAction->setShortcut(QKeySequence(Qt::Key_F6));
    connect(m_filmstripAction, &QAction::triggered, this,
            [this](bool checked) { setFilmstripVisible(checked, true); });

    m_infoAction = viewMenu->addAction(tr("Advanced Information"));
    m_infoAction->setCheckable(true);
    m_infoAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+I")));
    connect(m_infoAction, &QAction::triggered, this,
            [this](bool checked) { setAdvancedInfoVisible(checked, true); });

    viewMenu->addSeparator();
    m_fullscreenAction = viewMenu->addAction(tr("Fullscreen"));
    m_fullscreenAction->setCheckable(true);
    m_fullscreenAction->setShortcut(QKeySequence(Qt::Key_F11));
    connect(m_fullscreenAction, &QAction::triggered, this, [this]() { toggleFullscreen(); });

    m_preferencesAction = viewMenu->addAction(tr("Preferences…"));
    m_preferencesAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+,")));
    connect(m_preferencesAction, &QAction::triggered, this, &MainWindow::showPreferences);

    QMenu *helpMenu = new QMenu(tr("Help"), this);
    m_shortcutsAction = helpMenu->addAction(tr("Keyboard Shortcuts"));
    connect(m_shortcutsAction, &QAction::triggered, this, &MainWindow::showShortcuts);
    m_checkUpdatesAction = helpMenu->addAction(tr("Check for Updates…"));
    connect(m_checkUpdatesAction, &QAction::triggered, this, &MainWindow::checkForUpdates);
    helpMenu->addSeparator();
    m_aboutAction = helpMenu->addAction(tr("About PanoView"));
    connect(m_aboutAction, &QAction::triggered, this, &MainWindow::showAbout);

    m_exitFullscreenAction = new QAction(this);
    m_exitFullscreenAction->setShortcut(QKeySequence(Qt::Key_Escape));
    m_exitFullscreenAction->setEnabled(false);
    connect(m_exitFullscreenAction, &QAction::triggered, this, &MainWindow::toggleFullscreen);
    addAction(m_exitFullscreenAction);

    m_menuLayout->addWidget(makeMenuButton(tr("File"), fileMenu, m_topBar), 0, Qt::AlignVCenter);
    m_menuLayout->addWidget(makeMenuButton(tr("View"), viewMenu, m_topBar), 0, Qt::AlignVCenter);
    m_menuLayout->addWidget(makeMenuButton(tr("Help"), helpMenu, m_topBar), 0, Qt::AlignVCenter);

    connect(fileMenu, &QMenu::aboutToHide, this, [this]() { m_viewer->setFocus(Qt::OtherFocusReason); });
    connect(viewMenu, &QMenu::aboutToHide, this, [this]() { m_viewer->setFocus(Qt::OtherFocusReason); });
    connect(helpMenu, &QMenu::aboutToHide, this, [this]() { m_viewer->setFocus(Qt::OtherFocusReason); });

    if (m_filmstripAction)
        m_filmstripAction->setChecked(m_preferences.filmstripVisible);
    if (m_infoAction)
        m_infoAction->setChecked(m_showAdvancedInfo);
}

void MainWindow::connectSignals()
{
    connect(m_viewer, &Viewer::viewChanged, this, [this](double, double, double) {
        if (m_infoPanel && m_infoPanel->isVisible())
            updateInfoPanel();
    });
    connect(m_viewer, &Viewer::imageLoadStarted, this, &MainWindow::onImageLoadStarted);
    connect(m_viewer, &Viewer::imageLoaded, this, &MainWindow::onImageLoaded);
    connect(m_viewer, &Viewer::imageLoadFailed, this, &MainWindow::onImageLoadFailed);
    connect(m_viewer, &Viewer::notification, this, [this](const QString &message) { notify(message); });
    connect(m_viewer, &Viewer::autoRotateChanged, this, &MainWindow::onAutoRotateChanged);
    connect(m_viewer, &Viewer::dragActiveChanged, this, &MainWindow::onDragActiveChanged);
    connect(m_viewer, &Viewer::filesDropped, this, &MainWindow::onFilesDropped);
    connect(m_viewer, &Viewer::imageInfoChanged, this, [this]() {
        updateInfoPanel();
        updateEmptyState();
        updateStatusHint();
        positionOverlays();
    });

    connect(m_filmStrip, &FilmStrip::thumbnailClicked, this, [this](const QString &path) {
        if (path == m_viewer->currentImagePath() && !m_viewer->isLoading())
            return;
        m_viewer->loadImage(path);
    });
    connect(m_filmStrip, &FilmStrip::thumbnailRemoveRequested,
            this, &MainWindow::removeCarouselImage);

    connect(m_updater, &UpdateChecker::checkFinished, this, &MainWindow::onUpdateCheckFinished);
    connect(m_updater, &UpdateChecker::downloadProgress, this, [this](qint64 received, qint64 total) {
        if (!m_updateDownloading)
            return;
        if (total > 0) {
            const int percent = int(qMin<qint64>(100, received * 100 / total));
            notify(tr("Downloading PanoView update… %1%").arg(percent), 600000);
        } else {
            notify(tr("Downloading PanoView update…"), 600000);
        }
    });
    connect(m_updater, &UpdateChecker::downloadFinished, this, &MainWindow::onUpdateDownloadFinished);
}

void MainWindow::showWithFiles(const QStringList &files, int fullscreenOverride)
{
    bool fullscreen = m_preferences.startFullscreen;
    if (fullscreenOverride == 1)
        fullscreen = true;
    else if (fullscreenOverride == 0)
        fullscreen = false;

    if (fullscreen) {
        showFullScreen();
    } else {
        QScreen *screen = QGuiApplication::primaryScreen();
        const QRect available = screen ? screen->availableGeometry() : QRect(0, 0, 1440, 900);
        // Leave room for the window-manager frame and title bar so the window
        // is not clipped at the edge of the screen.
        const int width = qMax(320, qMin(1440, available.width() - 40));
        const int height = qMax(400, qMin(900, available.height() - 80));
        resize(width, height);
        move(available.center() - QPoint(width / 2, height / 2));
        show();
    }

    m_lastCursorPos = QCursor::pos();
    positionOverlays();
    QTimer::singleShot(0, this, [this]() { positionOverlays(); });

    if (!files.isEmpty())
        openFiles(files);
    updateEmptyState();
    if (!QApplication::activeModalWidget())
        m_viewer->setFocus(Qt::OtherFocusReason);
}

void MainWindow::openFiles(const QStringList &paths)
{
    QStringList supported;
    QStringList unsupported;
    for (const QString &path : paths) {
        const QFileInfo info(path);
        const QString absolute = info.absoluteFilePath();
        if (isSupportedImageFile(absolute))
            supported << absolute;
        else
            unsupported << path;
    }

    if (supported.isEmpty()) {
        if (!unsupported.isEmpty())
            showUnsupportedFiles(unsupported);
        return;
    }

    if (supported.size() > 1)
        m_viewer->setPlaylist(supported);
    else
        m_viewer->setPlaylist(QStringList());

    QSettings settings;
    settings.setValue(QStringLiteral("files/lastDirectory"),
                      QFileInfo(supported.first()).absolutePath());
    m_viewer->loadImage(supported.first());

    if (!unsupported.isEmpty())
        showUnsupportedFiles(unsupported);
    m_viewer->setFocus(Qt::OtherFocusReason);
}

void MainWindow::resizeEvent(QResizeEvent *event)
{
    QMainWindow::resizeEvent(event);
    positionOverlays();
    updateStatusHint();
}

void MainWindow::changeEvent(QEvent *event)
{
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange) {
        updateFullscreenUi();
    } else if (event->type() == QEvent::ActivationChange) {
        if (isActiveWindow() && isFullScreen())
            showTopBar();
    }
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_viewer && event->type() == QEvent::Resize)
        positionOverlays();
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    QMainWindow::closeEvent(event);
}

void MainWindow::positionOverlays()
{
    if (m_layingOut || !m_viewer || !m_topBar || !m_filmStrip || !m_emptyState || !m_dropOverlay)
        return;
    m_layingOut = true;

    const int width = m_viewer->width();
    const int height = m_viewer->height();

    m_topBar->setGeometry(0, 0, width, m_topBar->height());
    m_filmStrip->setGeometry(0, qMax(0, height - m_filmStrip->height()),
                             width, m_filmStrip->height());
    m_emptyState->setGeometry(0, 0, width, height);
    m_dropOverlay->setGeometry(16, 16, qMax(0, width - 32), qMax(0, height - 32));

    if (m_prevButton) {
        const int y = qMax(0, (height - m_prevButton->height()) / 2);
        m_prevButton->move(18, y);
    }
    if (m_nextButton) {
        const int y = qMax(0, (height - m_nextButton->height()) / 2);
        m_nextButton->move(qMax(0, width - m_nextButton->width() - 18), y);
    }

    if (m_infoPanel) {
        m_infoPanel->setFixedWidth(320);
        m_infoPanel->adjustSize();
        m_infoPanel->move(18, 54 + 12);
    }
    m_topBar->refreshTitlePosition();

    m_emptyState->raise();
    m_topBar->raise();
    m_filmStrip->raise();
    if (m_prevButton)
        m_prevButton->raise();
    if (m_nextButton)
        m_nextButton->raise();
    if (m_infoPanel && m_infoPanel->isVisible())
        m_infoPanel->raise();
    if (m_dropOverlay->isVisible())
        m_dropOverlay->raise();

    m_layingOut = false;
}

void MainWindow::applyViewerPreferences()
{
    m_viewer->setMouseSensitivity(m_preferences.mouseSensitivity);
    m_viewer->setInertiaEnabled(m_preferences.inertia);
    m_viewer->setAutoRotateSpeed(m_preferences.autoRotateSpeed);
    m_viewer->setAutoRotateResume(m_preferences.autoRotateResume);
    if (m_filmstripAction) {
        const QSignalBlocker blocker(m_filmstripAction);
        m_filmstripAction->setChecked(m_preferences.filmstripVisible);
    }
}

void MainWindow::applyFilmstripVisibility()
{
    if (!m_filmStrip)
        return;
    const bool visible = m_preferences.filmstripVisible && m_filmStrip->imageCount() > 0;
    m_filmStrip->setVisible(visible);
    if (m_filmstripAction) {
        const QSignalBlocker blocker(m_filmstripAction);
        m_filmstripAction->setChecked(m_preferences.filmstripVisible);
    }
    positionOverlays();
}

void MainWindow::applyAdvancedInfoVisibility()
{
    if (!m_infoPanel)
        return;
    const bool show = m_showAdvancedInfo && m_viewer->renderResolution().isValid();
    m_infoPanel->setVisible(show);
    if (show)
        updateInfoPanel();
    if (m_infoAction) {
        const QSignalBlocker blocker(m_infoAction);
        m_infoAction->setChecked(m_showAdvancedInfo);
    }
    positionOverlays();
}

void MainWindow::updateStatusHint()
{
    if (!m_statusHint || !m_viewer)
        return;
    m_statusHint->setVisible(m_viewer->renderResolution().isValid() && width() >= 1000);
}

void MainWindow::updateTitleAndStatus()
{
    const QString current = m_viewer->currentImagePath();
    const QSize source = m_viewer->sourceResolution();
    const QSize rendered = m_viewer->renderResolution();

    if (current.isEmpty() || !rendered.isValid()) {
        m_topBar->setTitle(tr("No panorama"));
        setWindowTitle(tr("PanoView — 360° panorama viewer — v%1").arg(panoViewVersion()));
        setBaseStatus(tr("No panorama open"));
        return;
    }

    const QString name = QFileInfo(current).fileName();
    m_topBar->setTitle(name);
    setWindowTitle(tr("PanoView — %1 — v%2").arg(name, panoViewVersion()));
    const QSize shown = source.isValid() ? source : rendered;
    setBaseStatus(tr("%1 — %2 × %3").arg(name).arg(shown.width()).arg(shown.height()));
}

void MainWindow::updateEmptyState()
{
    if (!m_emptyState)
        return;
    if (m_viewer->renderResolution().isValid()) {
        m_emptyState->hide();
        positionOverlays();
        return;
    }

    m_emptyState->show();
    if (m_viewer->isLoading() && !m_loadingPath.isEmpty()) {
        m_emptyTitle->setText(tr("Opening panorama…"));
        m_emptySubtitle->setText(QFileInfo(m_loadingPath).fileName());
    } else {
        m_emptyTitle->setText(tr("Drop a panorama to begin"));
        m_emptySubtitle->setText(
            tr("Open a JPG, PNG, TIFF, WebP or BMP file, or drop one here (Ctrl+O)."));
    }
    positionOverlays();
}

void MainWindow::updateInfoPanel()
{
    if (m_infoPanel)
        m_infoPanel->refresh(m_viewer);
}

void MainWindow::updateNavigation()
{
    const QStringList images = m_viewer->navigationImages();
    const QString current = m_viewer->isLoading() && !m_loadingPath.isEmpty()
                                ? m_loadingPath
                                : m_viewer->currentImagePath();
    m_filmStrip->setImages(images, current);
    const bool multiple = images.size() > 1;
    m_prevButton->setVisible(multiple);
    m_nextButton->setVisible(multiple);
    applyFilmstripVisibility();
    positionOverlays();
}

void MainWindow::updateAutoRotateUi()
{
    const bool enabled = m_viewer->autoRotate();
    m_autoRotateButton->setIcon(enabled ? Theme::accentIcon(QStringLiteral("pause"))
                                        : Theme::icon(QStringLiteral("play")));
    m_autoRotateButton->setToolTip(enabled ? tr("Stop auto-rotation (Space)")
                                           : tr("Start auto-rotation (Space)"));
    if (m_autoRotateAction) {
        const QSignalBlocker blocker(m_autoRotateAction);
        m_autoRotateAction->setChecked(enabled);
    }
}

void MainWindow::updateFullscreenUi()
{
    const bool fullscreen = isFullScreen();
    const bool changed = (fullscreen != m_wasFullScreen);
    m_wasFullScreen = fullscreen;

    if (m_fullscreenAction) {
        const QSignalBlocker blocker(m_fullscreenAction);
        m_fullscreenAction->setChecked(fullscreen);
    }
    if (m_exitFullscreenAction)
        m_exitFullscreenAction->setEnabled(fullscreen);
    if (m_fullscreenButton) {
        m_fullscreenButton->setIcon(fullscreen ? Theme::icon(QStringLiteral("compress"))
                                               : Theme::icon(QStringLiteral("expand")));
        m_fullscreenButton->setToolTip(fullscreen ? tr("Exit fullscreen (F11)")
                                                  : tr("Enter fullscreen (F11)"));
    }
    if (m_maximizeButton) {
        const bool restored = fullscreen || isMaximized();
        m_maximizeButton->setIcon(Theme::icon(restored ? QStringLiteral("restore")
                                                       : QStringLiteral("maximize")));
        m_maximizeButton->setToolTip(restored ? tr("Restore") : tr("Maximize"));
        m_maximizeButton->setAccessibleName(restored ? tr("Restore window")
                                                      : tr("Maximize window"));
    }
    if (m_windowControls)
        m_windowControls->setVisible(fullscreen);

    if (!changed)
        return;

    if (fullscreen) {
        startActivityPolling();
        showTopBar();
    } else {
        stopActivityPolling();
        showTopBar();
    }
}

void MainWindow::toggleFullscreen()
{
    if (isFullScreen())
        showNormal();
    else
        showFullScreen();
    m_viewer->setFocus(Qt::OtherFocusReason);
}

void MainWindow::startActivityPolling()
{
    m_lastCursorPos = QCursor::pos();
    if (!m_activityTimer->isActive())
        m_activityTimer->start();
    restartIdleTimer();
}

void MainWindow::stopActivityPolling()
{
    if (m_activityTimer)
        m_activityTimer->stop();
    if (m_idleTimer)
        m_idleTimer->stop();
    if (m_topBar) {
        m_topBar->show();
        m_topBar->raise();
    }
    m_topBarAutoHidden = false;
}

void MainWindow::showTopBar()
{
    if (!m_topBar)
        return;
    if (!m_topBar->isVisible())
        m_topBar->show();
    m_topBar->raise();
    m_topBar->refreshTitlePosition();
    m_topBarAutoHidden = false;
    if (isFullScreen())
        restartIdleTimer();
}

void MainWindow::restartIdleTimer()
{
    if (m_idleTimer && isFullScreen())
        m_idleTimer->start(3000);
    else if (m_idleTimer)
        m_idleTimer->stop();
}

void MainWindow::hideTopBarIfIdle()
{
    if (!isFullScreen())
        return;
    if (QApplication::activePopupWidget() || QApplication::activeModalWidget()
        || QApplication::mouseButtons() != Qt::NoButton
        || (m_viewer && m_viewer->isDragging())) {
        restartIdleTimer();
        return;
    }
    if (m_topBar && m_topBar->isVisible()) {
        m_topBar->hide();
        m_topBarAutoHidden = true;
    }
}

void MainWindow::pollActivity()
{
    if (!isFullScreen() || !isActiveWindow())
        return;
    const QPoint position = QCursor::pos();
    const bool buttonsDown = QApplication::mouseButtons() != Qt::NoButton;
    if (position != m_lastCursorPos || buttonsDown) {
        m_lastCursorPos = position;
        if (!m_topBar->isVisible() || m_topBarAutoHidden)
            showTopBar();
        else
            restartIdleTimer();
    }
}

void MainWindow::setBaseStatus(const QString &message)
{
    m_baseStatus = message;
    if (m_statusBar && !m_statusTransient)
        m_statusBar->showMessage(message);
}

void MainWindow::notify(const QString &message, int timeoutMs)
{
    if (!m_statusBar)
        return;
    m_statusTransient = true;
    m_statusBar->showMessage(message);
    m_statusTimer->start(timeoutMs);
}

void MainWindow::openFileDialog()
{
    QSettings settings;
    QString startDirectory = settings.value(QStringLiteral("files/lastDirectory")).toString();
    if (startDirectory.isEmpty() || !QDir(startDirectory).exists()) {
        const QString current = m_viewer->currentImagePath();
        if (!current.isEmpty())
            startDirectory = QFileInfo(current).absolutePath();
    }
    if (startDirectory.isEmpty() || !QDir(startDirectory).exists())
        startDirectory = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);

    const QStringList files = QFileDialog::getOpenFileNames(
        this, tr("Open Panorama"), startDirectory,
        tr("Images (*.jpg *.jpeg *.jpe *.png *.tif *.tiff *.webp *.bmp);;All files (*)"));
    if (!files.isEmpty())
        openFiles(files);
    m_viewer->setFocus(Qt::OtherFocusReason);
}

void MainWindow::showPreferences()
{
    PreferencesDialog dialog(m_preferences, this);
    if (dialog.exec() == QDialog::Accepted) {
        m_preferences = dialog.values();
        m_preferences.save();
        applyViewerPreferences();
        applyFilmstripVisibility();
    }
    if (isFullScreen())
        showTopBar();
    m_viewer->setFocus(Qt::OtherFocusReason);
}

void MainWindow::showAbout()
{
    QMessageBox box(this);
    box.setWindowTitle(tr("About PanoView"));
    box.setIconPixmap(QPixmap(QStringLiteral(":/icons/mark.png"))
                          .scaled(72, 72, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    box.setTextFormat(Qt::RichText);
    box.setText(tr("<b>PanoView %1</b><br>Professional 360° panorama viewer").arg(panoViewVersion()));
    box.setInformativeText(
        tr("Part of the PANO SOFTWARE family, alongside Panostitch.<br>"
           "Displays equirectangular panoramas with tiled GPU textures, "
           "mipmapping and anisotropic filtering."));
    auto *github = box.addButton(tr("Open GitHub"), QMessageBox::ActionRole);
    box.addButton(QMessageBox::Close);
    box.exec();
    if (box.clickedButton() == github)
        QDesktopServices::openUrl(QUrl(UpdateChecker::repositoryUrl()));
    m_viewer->setFocus(Qt::OtherFocusReason);
}

void MainWindow::showShortcuts()
{
    QMessageBox box(this);
    box.setWindowTitle(tr("Keyboard Shortcuts"));
    box.setIcon(QMessageBox::Information);
    box.setTextFormat(Qt::RichText);
    box.setText(tr(
        "<b>Navigation</b><br>"
        "Arrow keys / W A S D — pan<br>"
        "Mouse drag — look around<br>"
        "Mouse wheel, + / − — zoom<br>"
        "Double-click, R, Home — reset view<br>"
        "PageUp / PageDown — previous / next panorama<br><br>"
        "<b>Viewing</b><br>"
        "Space — start / stop auto-rotation<br>"
        "F6 — show / hide filmstrip<br>"
        "Ctrl+I — advanced information<br>"
        "F11 — fullscreen · Esc — leave fullscreen<br><br>"
        "<b>File</b><br>"
        "Ctrl+O — open panorama(s)<br>"
        "Ctrl+S — save default view<br>"
        "Ctrl+, — preferences · Ctrl+Q — exit"));
    box.addButton(QMessageBox::Close);
    box.exec();
    m_viewer->setFocus(Qt::OtherFocusReason);
}

void MainWindow::showUnsupportedFiles(const QStringList &paths)
{
    if (paths.isEmpty())
        return;
    QStringList names;
    const int shown = qMin(paths.size(), 8);
    for (int i = 0; i < shown; ++i)
        names << QFileInfo(paths.at(i)).fileName();
    if (paths.size() > shown)
        names << tr("… and %1 more").arg(paths.size() - shown);

    QMessageBox::warning(
        this, tr("PanoView — Unsupported files"),
        tr("These files are not supported panorama images and were ignored:\n\n%1\n\n"
           "Supported formats: JPEG, PNG, TIFF, WebP and BMP.")
            .arg(names.join(QLatin1Char('\n'))));
    m_viewer->setFocus(Qt::OtherFocusReason);
}

void MainWindow::checkForUpdates()
{
    if (m_updateChecking || m_updateDownloading || m_installing)
        return;
    setUpdateBusy(true, false);
    notify(tr("Checking for updates…"), 30000);
    m_updater->checkForUpdates();
}

void MainWindow::setUpdateBusy(bool checking, bool downloading)
{
    m_updateChecking = checking;
    m_updateDownloading = downloading;
    const bool busy = checking || downloading;
    if (m_updateButton) {
        m_updateButton->setEnabled(!busy);
        m_updateButton->setText(downloading ? tr("Downloading…") : (checking ? tr("Checking…") : tr("Update")));
    }
    if (m_checkUpdatesAction)
        m_checkUpdatesAction->setEnabled(!busy);
    if (m_topBar)
        m_topBar->refreshTitlePosition();
}

void MainWindow::showUpdateError(const QString &title, const QString &message)
{
    QMessageBox box(QMessageBox::Warning, title, message, QMessageBox::Ok, this);
    auto *open = box.addButton(tr("Open Release Page"), QMessageBox::ActionRole);
    box.exec();
    if (box.clickedButton() == open)
        QDesktopServices::openUrl(QUrl(UpdateChecker::releaseUrl(m_updateInfo)));
    m_viewer->setFocus(Qt::OtherFocusReason);
}

void MainWindow::onUpdateCheckFinished(const UpdateInfo &info, const QString &error)
{
    setUpdateBusy(false, false);
    m_updateInfo = info;

    if (!error.isEmpty()) {
        notify(error, 8000);
        showUpdateError(tr("Could not check for updates"), error);
        return;
    }

    if (!info.newer) {
        notify(tr("PanoView is up to date (v%1).").arg(info.currentVersion), 6000);
        QMessageBox box(QMessageBox::Information, tr("PanoView updates"),
                        tr("PanoView is up to date.\n\nVersion %1 is the latest published release.")
                            .arg(info.latestVersion),
                        QMessageBox::Ok, this);
        auto *open = box.addButton(tr("Open Releases"), QMessageBox::ActionRole);
        box.exec();
        if (box.clickedButton() == open)
            QDesktopServices::openUrl(QUrl(UpdateChecker::releaseUrl(info)));
        m_viewer->setFocus(Qt::OtherFocusReason);
        return;
    }

    notify(tr("PanoView %1 is available.").arg(info.latestVersion), 6000);
    UpdateDialog dialog(info, this);
    dialog.exec();

    if (dialog.choice() == UpdateDialogChoice::Download)
        startUpdateDownload(info);
    else if (dialog.choice() == UpdateDialogChoice::OpenReleasePage)
        QDesktopServices::openUrl(QUrl(UpdateChecker::releaseUrl(info)));
    m_viewer->setFocus(Qt::OtherFocusReason);
}

void MainWindow::startUpdateDownload(const UpdateInfo &info)
{
    if (m_updateDownloading)
        return;
    m_updateInfo = info;
    setUpdateBusy(false, true);
    notify(tr("Downloading PanoView update…"), 600000);
    m_updater->downloadUpdate(info);
}

void MainWindow::onUpdateDownloadFinished(const QString &filePath, const QString &error)
{
    setUpdateBusy(false, false);
    if (!error.isEmpty()) {
        notify(tr("Update download failed."), 6000);
        showUpdateError(tr("Update download failed"), error);
        return;
    }

    notify(tr("PanoView update downloaded."), 6000);
    QMessageBox box(this);
    box.setWindowTitle(tr("Update downloaded"));
    box.setIcon(QMessageBox::Information);
    box.setText(tr("PanoView %1 has been downloaded.").arg(m_updateInfo.latestVersion));
    box.setInformativeText(
        tr("Install it now? The package is saved at:\n%1").arg(QDir::toNativeSeparators(filePath)));
    auto *install = box.addButton(tr("Install Now"), QMessageBox::AcceptRole);
    auto *open = box.addButton(tr("Open Folder"), QMessageBox::ActionRole);
    box.addButton(QMessageBox::Close);
    box.setDefaultButton(install);
    install->setProperty("primary", true);
    install->style()->unpolish(install);
    install->style()->polish(install);
    box.exec();

    if (box.clickedButton() == install)
        installDownloadedUpdate(filePath);
    else if (box.clickedButton() == open)
        QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(filePath).absolutePath()));
    m_viewer->setFocus(Qt::OtherFocusReason);
}

void MainWindow::installDownloadedUpdate(const QString &path)
{
    if (m_installing)
        return;
    m_installing = true;
    if (m_updateButton)
        m_updateButton->setEnabled(false);
    QApplication::setOverrideCursor(Qt::WaitCursor);
    QString error;
    const bool installed = UpdateChecker::installPackage(path, &error);
    QApplication::restoreOverrideCursor();
    m_installing = false;
    if (m_updateButton)
        m_updateButton->setEnabled(true);

    if (installed) {
        QMessageBox::information(
            this, tr("PanoView updated"),
            tr("PanoView %1 has been installed.\n\nRestart PanoView to use the new version.")
                .arg(m_updateInfo.latestVersion));
    } else {
        QMessageBox::warning(this, tr("Update not installed"),
                             tr("PanoView could not install the update.\n\n%1").arg(error));
    }
    m_viewer->setFocus(Qt::OtherFocusReason);
}

void MainWindow::onImageLoadStarted(const QString &path)
{
    m_loadingPath = path;
    setBaseStatus(tr("Loading %1…").arg(QFileInfo(path).fileName()));
    updateNavigation();
    updateEmptyState();
}

void MainWindow::onImageLoaded(const QString &path)
{
    m_loadingPath.clear();
    updateTitleAndStatus();
    updateNavigation();
    updateEmptyState();
    applyAdvancedInfoVisibility();
    updateInfoPanel();
    updateStatusHint();
    updateAutoRotateUi();
    if (!QApplication::activeModalWidget())
        m_viewer->setFocus(Qt::OtherFocusReason);
    Q_UNUSED(path);
}

void MainWindow::onImageLoadFailed(const QString &path, const QString &message)
{
    m_loadingPath.clear();
    updateTitleAndStatus();
    updateNavigation();
    updateEmptyState();
    updateInfoPanel();
    updateStatusHint();
    QMessageBox::warning(this, tr("PanoView — Could not load image"),
                         tr("%1\n\n%2").arg(path, message));
    m_viewer->setFocus(Qt::OtherFocusReason);
}

void MainWindow::removeCarouselImage(const QString &path)
{
    if (!m_viewer)
        return;
    if (!m_viewer->removeFromNavigation(path)) {
        notify(tr("At least one panorama must remain in the filmstrip."), 3000);
        return;
    }
    updateNavigation();
    notify(tr("Removed from filmstrip — file kept on disk."), 3000);
}

void MainWindow::onFilesDropped(const QStringList &supported, const QStringList &unsupported)
{
    if (!unsupported.isEmpty()) {
        showUnsupportedFiles(unsupported);
        return;
    }
    if (supported.isEmpty()) {
        QMessageBox::warning(this, tr("PanoView"),
                             tr("No supported panorama images were dropped."));
        m_viewer->setFocus(Qt::OtherFocusReason);
    }
}

void MainWindow::onDragActiveChanged(bool active)
{
    if (active) {
        m_dropOverlay->show();
        m_dropOverlay->raise();
    } else {
        m_dropOverlay->hide();
    }
}

void MainWindow::onAutoRotateChanged(bool)
{
    updateAutoRotateUi();
}

void MainWindow::setFilmstripVisible(bool visible, bool persist)
{
    m_preferences.filmstripVisible = visible;
    if (persist) {
        QSettings settings;
        settings.setValue(QStringLiteral("view/filmstripVisible"), visible);
    }
    if (m_filmstripAction && m_filmstripAction->isChecked() != visible) {
        const QSignalBlocker blocker(m_filmstripAction);
        m_filmstripAction->setChecked(visible);
    }
    applyFilmstripVisibility();
}

void MainWindow::setAdvancedInfoVisible(bool visible, bool persist)
{
    m_showAdvancedInfo = visible;
    if (persist) {
        QSettings settings;
        settings.setValue(QStringLiteral("view/advancedInfo"), visible);
    }
    if (m_infoAction && m_infoAction->isChecked() != visible) {
        const QSignalBlocker blocker(m_infoAction);
        m_infoAction->setChecked(visible);
    }
    applyAdvancedInfoVisibility();
}
