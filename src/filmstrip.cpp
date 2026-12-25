#include "filmstrip.h"
#include "imageloader.h"

#include <QFileInfo>
#include <QFont>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QImageReader>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QResizeEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QShowEvent>
#include <QTimer>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QtConcurrent>
#include <algorithm>
#include <utility>

namespace {
constexpr int kThumbWidth = 104;
constexpr int kThumbHeight = 72;
constexpr int kDecodeWidth = kThumbWidth * 2;
constexpr int kDecodeHeight = kThumbHeight * 2;
constexpr int kScrollStep = 120;
} // namespace

ThumbnailButton::ThumbnailButton(const QString &path, int number, QWidget *parent)
    : QAbstractButton(parent), m_path(path), m_number(number)
{
    setFocusPolicy(Qt::NoFocus);
    setCursor(Qt::PointingHandCursor);
    setToolTip(QFileInfo(path).fileName());
    setAccessibleName(QStringLiteral("Frame %1: %2").arg(number).arg(QFileInfo(path).fileName()));
    setFixedSize(sizeHint());
}

QSize ThumbnailButton::sizeHint() const
{
    return QSize(kThumbWidth, kThumbHeight);
}

void ThumbnailButton::setThumbnail(const QImage &image)
{
    m_thumbnail = image;
    update();
}

void ThumbnailButton::setCurrent(bool current)
{
    if (m_current == current)
        return;
    m_current = current;
    update();
}

void ThumbnailButton::enterEvent(QEnterEvent *event)
{
    m_hover = true;
    update();
    QAbstractButton::enterEvent(event);
}

void ThumbnailButton::leaveEvent(QEvent *event)
{
    m_hover = false;
    update();
    QAbstractButton::leaveEvent(event);
}

void ThumbnailButton::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const QRectF bounds = QRectF(rect()).adjusted(1.0, 1.0, -1.0, -1.0);
    QPainterPath shape;
    shape.addRoundedRect(bounds, 5.0, 5.0);

    QColor background;
    if (m_current)
        background = QColor(m_hover ? QStringLiteral("#34452b") : QStringLiteral("#2b3727"));
    else
        background = QColor(m_hover ? QStringLiteral("#15181a") : QStringLiteral("#0c0e0f"));
    painter.fillPath(shape, background);

    if (!m_thumbnail.isNull()) {
        const QRectF imageArea = bounds.adjusted(3.0, 3.0, -3.0, -3.0);
        QSizeF imageSize = m_thumbnail.size();
        imageSize.scale(imageArea.size(), Qt::KeepAspectRatio);
        QRectF target(QPointF(0.0, 0.0), imageSize);
        target.moveCenter(imageArea.center());
        painter.drawImage(target, m_thumbnail);
    } else {
        QFont placeholderFont = font();
        placeholderFont.setPixelSize(15);
        painter.setFont(placeholderFont);
        painter.setPen(QColor(QStringLiteral("#5c646a")));
        painter.drawText(bounds, Qt::AlignCenter, QStringLiteral("…"));
    }

    if (m_current) {
        painter.setPen(QPen(QColor(QStringLiteral("#c3f36a")), 2.0));
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(bounds.adjusted(0.5, 0.5, -0.5, -0.5), 4.0, 4.0);
    } else if (m_hover) {
        painter.setPen(QPen(QColor(QStringLiteral("#43494f")), 1.0));
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(bounds.adjusted(0.5, 0.5, -0.5, -0.5), 4.5, 4.5);
    }

    const QRectF badge(bounds.left() + 6.0, bounds.top() + 6.0, 27.0, 17.0);
    QPainterPath badgeShape;
    badgeShape.addRoundedRect(badge, 4.0, 4.0);
    painter.fillPath(badgeShape,
                     m_current ? QColor(QStringLiteral("#c3f36a")) : QColor(17, 19, 21, 220));
    QFont badgeFont = font();
    badgeFont.setPixelSize(10);
    badgeFont.setBold(true);
    painter.setFont(badgeFont);
    painter.setPen(m_current ? QColor(QStringLiteral("#18210d")) : QColor(QStringLiteral("#edf0f1")));
    painter.drawText(badge, Qt::AlignCenter, QString::number(m_number));
}

FilmStrip::FilmStrip(QWidget *parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("filmStrip"));
    setAttribute(Qt::WA_StyledBackground, true);
    setFocusPolicy(Qt::NoFocus);
    setFixedHeight(122);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setAccessibleName(QStringLiteral("Image filmstrip"));

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    m_scroll = new QScrollArea(this);
    m_scroll->setObjectName(QStringLiteral("filmStripScroll"));
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setWidgetResizable(true);
    m_scroll->setFocusPolicy(Qt::NoFocus);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->viewport()->setFocusPolicy(Qt::NoFocus);
    m_scroll->viewport()->setStyleSheet(QStringLiteral("background: transparent;"));
    m_scroll->viewport()->installEventFilter(this);
    m_scroll->horizontalScrollBar()->setSingleStep(kScrollStep);
    root->addWidget(m_scroll);

    m_content = new QWidget(m_scroll);
    m_content->setObjectName(QStringLiteral("filmStripContent"));
    m_content->setFocusPolicy(Qt::NoFocus);
    m_content->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Preferred);
    m_content->installEventFilter(this);

    m_layout = new QHBoxLayout(m_content);
    m_layout->setContentsMargins(12, 7, 12, 7);
    m_layout->setSpacing(6);
    m_layout->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_scroll->setWidget(m_content);

    m_message = new QLabel(tr("No panorama images in this folder."), m_content);
    m_message->setObjectName(QStringLiteral("filmStripMessage"));
    m_message->setAlignment(Qt::AlignCenter);
    m_message->setFocusPolicy(Qt::NoFocus);
    m_message->hide();

    m_pool.setMaxThreadCount(2);

    m_visibleTimer = new QTimer(this);
    m_visibleTimer->setSingleShot(true);
    m_visibleTimer->setInterval(0);
    connect(m_visibleTimer, &QTimer::timeout,
            this, &FilmStrip::loadVisibleThumbnails);
    connect(m_scroll->horizontalScrollBar(), &QScrollBar::valueChanged,
            this, [this](int) {
                if (m_visibleTimer)
                    m_visibleTimer->start();
            });
}

FilmStrip::~FilmStrip()
{
    ++m_generation;
    if (m_cancel)
        m_cancel->store(true);
    clearThumbnails();
}

void FilmStrip::clearThumbnails()
{
    if (m_visibleTimer)
        m_visibleTimer->stop();
    m_requested.clear();
    if (m_layout && m_message) {
        m_layout->removeWidget(m_message);
        m_message->hide();
    }
    for (ThumbnailButton *button : std::as_const(m_buttons)) {
        if (m_layout)
            m_layout->removeWidget(button);
        button->deleteLater();
    }
    m_buttons.clear();
    m_paths.clear();
    m_currentPath.clear();
}

ThumbnailButton *FilmStrip::addThumbnailButton(const QString &path, int number)
{
    auto *button = new ThumbnailButton(path, number, m_content);
    button->installEventFilter(this);
    connect(button, &QAbstractButton::clicked, this, [this, path]() {
        setCurrent(path);
        emit thumbnailClicked(path);
    });
    m_layout->addWidget(button, 0, Qt::AlignVCenter);
    m_buttons.insert(path, button);
    return button;
}

void FilmStrip::setImages(const QStringList &paths, const QString &currentPath)
{
    QStringList filtered;
    filtered.reserve(paths.size());
    for (const QString &path : paths) {
        const QString absolute = QFileInfo(path).absoluteFilePath();
        if (isSupportedImageFile(absolute))
            filtered << absolute;
    }
    filtered.removeDuplicates();

    if (filtered == m_paths && !m_buttons.isEmpty()) {
        setCurrent(currentPath);
        return;
    }

    ++m_generation;
    if (m_cancel)
        m_cancel->store(true);
    m_cancel = std::make_shared<std::atomic_bool>(false);

    clearThumbnails();
    m_paths = filtered;
    m_currentPath = QFileInfo(currentPath).absoluteFilePath();

    if (m_paths.isEmpty()) {
        m_message->show();
        m_layout->addWidget(m_message, 1, Qt::AlignCenter);
        return;
    }

    for (int index = 0; index < m_paths.size(); ++index) {
        ThumbnailButton *button = addThumbnailButton(m_paths.at(index), index + 1);
        button->setCurrent(m_paths.at(index) == m_currentPath);
    }

    QTimer::singleShot(0, this, [this]() {
        scrollToCurrent();
        if (m_visibleTimer)
            m_visibleTimer->start();
    });
}

void FilmStrip::setCurrent(const QString &path)
{
    const QString absolute = QFileInfo(path).absoluteFilePath();
    m_currentPath = absolute;
    for (auto it = m_buttons.cbegin(); it != m_buttons.cend(); ++it)
        it.value()->setCurrent(it.key() == absolute);
    QTimer::singleShot(0, this, [this]() {
        scrollToCurrent();
        if (m_visibleTimer)
            m_visibleTimer->start();
    });
}

void FilmStrip::scrollToCurrent()
{
    ThumbnailButton *button = m_buttons.value(m_currentPath, nullptr);
    if (button)
        m_scroll->ensureWidgetVisible(button, kThumbWidth, 0);
}

void FilmStrip::loadThumbnail(const QString &path, quint64 generation,
                              const std::shared_ptr<std::atomic_bool> &cancel)
{
    auto *watcher = new QFutureWatcher<QImage>(this);
    connect(watcher, &QFutureWatcher<QImage>::finished, this,
            [this, watcher, path, generation]() {
                const QImage image = watcher->result();
                watcher->deleteLater();
                if (generation != m_generation)
                    return;
                ThumbnailButton *button = m_buttons.value(path, nullptr);
                if (button && !image.isNull())
                    button->setThumbnail(image);
            });

    watcher->setFuture(QtConcurrent::run(&m_pool, [path, cancel]() -> QImage {
        if (cancel && cancel->load(std::memory_order_relaxed))
            return {};
        QImageReader reader(path);
        reader.setAutoTransform(false);
        if (!reader.canRead())
            return {};
        const QSize original = reader.size();
        if (original.isValid() && !original.isEmpty()) {
            QSize target = original.scaled(QSize(kDecodeWidth, kDecodeHeight), Qt::KeepAspectRatio);
            if (target.width() > original.width() || target.height() > original.height())
                target = original;
            reader.setScaledSize(target);
        }
        QImage image = reader.read();
        if (image.isNull() || (cancel && cancel->load(std::memory_order_relaxed)))
            return {};
        if (image.width() > kDecodeWidth || image.height() > kDecodeHeight)
            image = image.scaled(QSize(kDecodeWidth, kDecodeHeight), Qt::KeepAspectRatio,
                                 Qt::SmoothTransformation);
        return image;
    }));
}

void FilmStrip::loadVisibleThumbnails()
{
    if (!isVisible() || !m_scroll || !m_content || m_paths.isEmpty())
        return;
    const int viewportWidth = m_scroll->viewport()->width();
    if (viewportWidth <= 0)
        return;

    const int first = m_scroll->horizontalScrollBar()->value();
    const int last = first + viewportWidth;
    // Decode one extra cell on either side so a scroll step does not show an
    // empty placeholder. Buttons use content coordinates, like the scroll bar.
    const QRect visible(first - kThumbWidth, 0,
                        (last - first) + 2 * kThumbWidth,
                        qMax(1, m_content->height()));
    for (const QString &path : m_paths) {
        if (m_requested.contains(path))
            continue;
        ThumbnailButton *button = m_buttons.value(path, nullptr);
        if (!button || !button->geometry().intersects(visible))
            continue;
        m_requested.insert(path);
        loadThumbnail(path, m_generation, m_cancel);
    }
}

void FilmStrip::handleWheel(QWheelEvent *event)
{
    int delta = event->angleDelta().y();
    if (delta == 0)
        delta = event->angleDelta().x();
    if (delta == 0)
        delta = event->pixelDelta().y();
    if (delta == 0)
        return;
    QScrollBar *bar = m_scroll->horizontalScrollBar();
    bar->setValue(bar->value() - delta);
}

bool FilmStrip::eventFilter(QObject *watched, QEvent *event)
{
    if ((event->type() == QEvent::Resize || event->type() == QEvent::Show)
        && (watched == m_scroll->viewport() || watched == m_content)) {
        if (m_visibleTimer)
            m_visibleTimer->start();
    }
    if (event->type() == QEvent::Wheel
        && (watched == m_scroll->viewport() || watched == m_content
            || (qobject_cast<QAbstractButton *>(watched)
                && qobject_cast<QAbstractButton *>(watched)->parentWidget() == m_content))) {
        handleWheel(static_cast<QWheelEvent *>(event));
        return true;
    }
    return QWidget::eventFilter(watched, event);
}

void FilmStrip::wheelEvent(QWheelEvent *event)
{
    handleWheel(event);
    event->accept();
}

void FilmStrip::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    if (m_visibleTimer)
        m_visibleTimer->start();
}

void FilmStrip::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    if (m_visibleTimer)
        m_visibleTimer->start();
}
