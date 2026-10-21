#pragma once
#include <QImage>
#include <QPoint>
#include <QSize>
#include <QPainter>
#include <QBrush>
#include <QByteArray>

class EditMode {
public:
    bool active = false;
    bool drawing = false;
    QImage mask;          // Grayscale mask (0=keep, 255=remove)
    QSize imageSize;
    int brushRadius = 30;

    void init(const QSize &size) {
        imageSize = size;
        mask = QImage(size, QImage::Format_Grayscale8);
        mask.fill(0);
    }

    void brush(const QPoint &pos, int radius = -1) {
        if (!active || imageSize.isEmpty()) return;
        int r = (radius < 0) ? brushRadius : radius;
        QPainter p(&mask);
        p.setBrush(QBrush(Qt::white));
        p.setPen(Qt::NoPen);
        p.drawEllipse(pos, r, r);
        p.end();
    }

    void clear() {
        if (mask.size() == imageSize) mask.fill(0);
    }

    QImage getMaskImage() const { return mask; }
    bool hasSelection() const {
        return mask.bits() != nullptr && 
               QByteArray(reinterpret_cast<const char*>(mask.constBits()), mask.sizeInBytes()).contains(1);
    }
};
