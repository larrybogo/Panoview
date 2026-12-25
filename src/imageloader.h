#pragma once

#include <QImage>
#include <QSize>
#include <QString>
#include <QStringList>
#include <atomic>
#include <memory>

// A panorama is uploaded as a 2D texture array. Each array layer holds one
// tile of the source image, padded with a small overlap so bilinear/mipmap
// filtering never shows a seam at a tile boundary.
struct TileLayout {
    int imageW = 0;
    int imageH = 0;
    int cols = 1;
    int rows = 1;
    int tileW = 0;
    int tileH = 0;
    int pad = 0;
    int layerW = 0;
    int layerH = 0;
    int layers = 1;
    qint64 textureBytes = 0;
};

constexpr int kTilePadding = 8;

// Work out a tile grid whose layers all fit inside maxTextureSize.
TileLayout computeTileLayout(int width, int height, int maxTextureSize);

struct ImageLoadSettings {
    int maxTextureSize = 0;
    qint64 textureBudgetBytes = 0;
};

struct ImageLoadResult {
    QImage image;
    QSize sourceSize;
    TileLayout layout;
    QString error;
    bool cancelled = false;
    qint64 decodeMs = 0;
};

QStringList supportedImagePatterns();
bool isSupportedImageFile(const QString &path);

// Decode an image for the GPU. This is designed to run on a worker thread:
// QImage decoding and scaling happen here, never QPixmap or OpenGL work.
// If the source is larger than the texture budget it is decoded at a reduced
// size rather than being rejected. Cancellation is cooperative.
ImageLoadResult loadImageForGpu(const QString &path,
                                const ImageLoadSettings &settings,
                                const std::shared_ptr<std::atomic_bool> &cancel);
