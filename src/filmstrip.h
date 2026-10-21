#pragma once

#include <QWidget>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPixmap>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QFileInfo>
#include <QDir>
#include <QImage>
#include <QtConcurrent>
#include <QFutureWatcher>
#include <QTimer>

class ClickableLabel : public QLabel {
    Q_OBJECT
public:
    explicit ClickableLabel(QWidget *parent = nullptr) : QLabel(parent) {
        setCursor(Qt::PointingHandCursor);
        setMouseTracking(true);
    }
signals:
    void clicked(const QString &path);
protected:
    void mousePressEvent(QMouseEvent *e) override {
        if (e->button() == Qt::LeftButton) {
            emit clicked(property("imagePath").toString());
        }
        QLabel::mousePressEvent(e);
    }
};

class FilmStrip : public QWidget {
    Q_OBJECT
public:
    explicit FilmStrip(QWidget *parent = nullptr) : QWidget(parent) {
        setFixedHeight(140);
        layout = new QHBoxLayout(this);
        layout->setContentsMargins(10, 5, 10, 5);
        layout->setSpacing(4);
        setStyleSheet("background: transparent;");
        setMouseTracking(true);
    }

    void loadFolder(const QString &folderPath, const QString &currentImage = "") {
        if (folderPath == currentFolder && !thumbLabels.isEmpty()) {
            highlightCurrent(currentImage);
            return;
        }
        currentFolder = folderPath;
        currentImageOnLoad = currentImage;

        clearThumbs();

        QDir dir(folderPath);
        if (!dir.exists()) return;

        QStringList filters;
        filters << "*.jpg" << "*.jpeg" << "*.png";
        fileList = dir.entryInfoList(filters, QDir::Files, QDir::Name);

        if (fileList.isEmpty()) return;

        // Show loading text
        loadingLabel = new QLabel("Loading thumbnails...", this);
        loadingLabel->setStyleSheet("color: #aaa; font-size: 11px;");
        loadingLabel->setFixedHeight(15);
        layout->addWidget(loadingLabel);

        // Launch async thumbnail loading
        QFileInfoList filesToLoad = fileList;
        QtConcurrent::run([this, filesToLoad]() {
            for (int i = 0; i < filesToLoad.size(); ++i) {
                QImage img(filesToLoad[i].absoluteFilePath());
                if (!img.isNull()) {
                    QImage thumb = img.scaled(100, 75, Qt::KeepAspectRatio, Qt::FastTransformation);
                    QPixmap pixmap = QPixmap::fromImage(thumb);
                    QString filePath = filesToLoad[i].absoluteFilePath();
                    int idx = i;
                    QMetaObject::invokeMethod(this, [this, idx, pixmap, filePath]() {
                        addThumb(filePath, pixmap);
                    }, Qt::QueuedConnection);
                }
            }
            QMetaObject::invokeMethod(this, [this]() {
                finishLoading();
            }, Qt::QueuedConnection);
        });
    }

    void addSingleImage(const QString &path) {
        // Avoid duplicates
        for (ClickableLabel *label : thumbLabels) {
            if (label->property("imagePath").toString() == path) {
                highlightCurrent(path);
                return;
            }
        }

        if (loadingLabel) {
            layout->removeWidget(loadingLabel);
            loadingLabel->deleteLater();
            loadingLabel = nullptr;
        }

        // Load just this one image, async
        QtConcurrent::run([this, path]() {
            QImage img(path);
            if (img.isNull()) return;
            QImage thumb = img.scaled(100, 75, Qt::KeepAspectRatio, Qt::FastTransformation);
            QPixmap pixmap = QPixmap::fromImage(thumb);
            QMetaObject::invokeMethod(this, [this, path, pixmap]() {
                addThumb(path, pixmap);
            }, Qt::QueuedConnection);
        });
    }

    void clearThumbs() {
        for (ClickableLabel *label : thumbLabels) {
            layout->removeWidget(label);
            label->deleteLater();
        }
        thumbLabels.clear();
        if (loadingLabel) {
            layout->removeWidget(loadingLabel);
            loadingLabel->deleteLater();
            loadingLabel = nullptr;
        }
    }

    ~FilmStrip() {
        clearThumbs();
    }

signals:
    void thumbnailClicked(const QString &path);

private:
    void addThumb(const QString &path, const QPixmap &pixmap) {
        ClickableLabel *thumb = new ClickableLabel(this);
        thumb->setFixedSize(100, 75);
        thumb->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        thumb->setProperty("imagePath", path);
        thumb->setPixmap(pixmap);
        if (path == currentImageOnLoad) {
            thumb->setStyleSheet(
                "ClickableLabel { border: 3px solid #4488ff; border-radius: 3px; }"
            );
        } else {
            thumb->setStyleSheet(
                "ClickableLabel { border: 2px solid #444; border-radius: 3px; }"
                "ClickableLabel:hover { border: 2px solid #888; }"
            );
        }
        connect(thumb, &ClickableLabel::clicked, this, &FilmStrip::onThumbClicked);
        thumbLabels.append(thumb);
        layout->addWidget(thumb);
        update();
    }

    void finishLoading() {
        if (loadingLabel) {
            layout->removeWidget(loadingLabel);
            loadingLabel->deleteLater();
            loadingLabel = nullptr;
        }
        highlightCurrent(currentImageOnLoad);
    }

    void highlightCurrent(const QString &currentImage) {
        for (ClickableLabel *label : thumbLabels) {
            QString path = label->property("imagePath").toString();
            if (path == currentImage) {
                label->setStyleSheet(
                    "ClickableLabel { border: 3px solid #4488ff; border-radius: 3px; }"
                );
            } else {
                label->setStyleSheet(
                    "ClickableLabel { border: 2px solid #444; border-radius: 3px; }"
                    "ClickableLabel:hover { border: 2px solid #888; }"
                );
            }
        }
    }

    void onThumbClicked(const QString &path) {
        emit thumbnailClicked(path);
    }

    QHBoxLayout *layout;
    QList<ClickableLabel *> thumbLabels;
    QLabel *loadingLabel = nullptr;
    QString currentFolder;
    QString currentImageOnLoad;
    QFileInfoList fileList;
};
