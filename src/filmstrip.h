#pragma once

#include <QAbstractButton>
#include <QEnterEvent>
#include <QHash>
#include <QImage>
#include <QResizeEvent>
#include <QSet>
#include <QShowEvent>
#include <QStringList>
#include <QThreadPool>
#include <QWidget>
#include <atomic>
#include <memory>

class QHBoxLayout;
class QLabel;
class QMouseEvent;
class QScrollArea;
class QTimer;
class QWheelEvent;

// One filmstrip cell. It paints QImage directly on the GUI thread, so the
// (expensive) decode and downscale can happen off-thread without creating any
// QPixmap there.
class ThumbnailButton : public QAbstractButton {
    Q_OBJECT
public:
    ThumbnailButton(const QString &path, int number, QWidget *parent = nullptr);

    QString imagePath() const { return m_path; }
    int number() const { return m_number; }
    void setThumbnail(const QImage &image);
    void setCurrent(bool current);
    void setRemovable(bool removable);
    bool isCurrent() const { return m_current; }

    QSize sizeHint() const override;

signals:
    void removeRequested(const QString &path);

protected:
    void paintEvent(QPaintEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;

private:
    QRect removeRect() const;

    QString m_path;
    int m_number = 0;
    QImage m_thumbnail;
    bool m_current = false;
    bool m_hover = false;
    bool m_removable = true;
    bool m_removeHover = false;
    bool m_removePressed = false;
};

class FilmStrip : public QWidget {
    Q_OBJECT
public:
    explicit FilmStrip(QWidget *parent = nullptr);
    ~FilmStrip() override;

    // Shows a folder or an explicit multi-file list. Thumbnail generation is
    // incremental; selecting a cell highlights it immediately.
    void setImages(const QStringList &paths, const QString &currentPath);
    void setCurrent(const QString &path);
    void scrollToCurrent();

    int imageCount() const { return m_buttons.size(); }
    QStringList images() const { return m_paths; }
    QString currentImage() const { return m_currentPath; }

signals:
    void thumbnailClicked(const QString &path);
    void thumbnailRemoveRequested(const QString &path);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    void clearThumbnails();
    ThumbnailButton *addThumbnailButton(const QString &path, int number);
    void loadThumbnail(const QString &path, quint64 generation,
                       const std::shared_ptr<std::atomic_bool> &cancel);
    void loadVisibleThumbnails();
    void handleWheel(QWheelEvent *event);

    QScrollArea *m_scroll = nullptr;
    QWidget *m_content = nullptr;
    QHBoxLayout *m_layout = nullptr;
    QLabel *m_message = nullptr;
    QTimer *m_visibleTimer = nullptr;
    QStringList m_paths;
    QString m_currentPath;
    QHash<QString, ThumbnailButton *> m_buttons;
    QSet<QString> m_requested;
    QThreadPool m_pool;
    quint64 m_generation = 0;
    std::shared_ptr<std::atomic_bool> m_cancel;
};
