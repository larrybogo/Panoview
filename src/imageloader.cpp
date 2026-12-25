#include "imageloader.h"

#include <QElapsedTimer>
#include <QFileInfo>
#include <QImageReader>
#include <QSet>
#include <algorithm>
#include <cmath>

namespace {

// Upper bound on a content tile. Smaller tiles keep individual allocations
// modest; the padded layer must still fit GL_MAX_TEXTURE_SIZE.
constexpr int kMaxTileContent = 8192;

bool wasCancelled(const std::shared_ptr<std::atomic_bool> &cancel)
{
    return cancel && cancel->load(std::memory_order_relaxed);
}

QString readerErrorText(const QImageReader &reader)
{
    const QString message = reader.errorString();
    return message.isEmpty() ? QStringLiteral("unsupported or corrupted image") : message;
}

QSize scaledSizeForBudget(const QSize &source, const ImageLoadSettings &settings)
{
    if (!source.isValid() || source.isEmpty() || settings.textureBudgetBytes <= 0)
        return source;

    QSize target = source;
    for (int i = 0; i < 24; ++i) {
        const TileLayout layout = computeTileLayout(target.width(), target.height(), settings.maxTextureSize);
        if (layout.textureBytes <= settings.textureBudgetBytes)
            break;
        double factor = std::sqrt(double(settings.textureBudgetBytes) / double(qMax<qint64>(1, layout.textureBytes)));
        factor = qBound(0.05, factor * 0.98, 0.95);
        const QSize next(qMax(1, int(std::lround(target.width() * factor))),
                         qMax(1, int(std::lround(target.height() * factor))));
        if (next == target)
            break;
        target = next;
    }
    return target;
}

} // namespace

QStringList supportedImagePatterns()
{
    return {
        QStringLiteral("*.jpg"), QStringLiteral("*.jpeg"), QStringLiteral("*.jpe"),
        QStringLiteral("*.png"), QStringLiteral("*.tif"), QStringLiteral("*.tiff"),
        QStringLiteral("*.webp"), QStringLiteral("*.bmp")
    };
}

bool isSupportedImageFile(const QString &path)
{
    static const QSet<QString> extensions = {
        QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("jpe"),
        QStringLiteral("png"), QStringLiteral("tif"), QStringLiteral("tiff"),
        QStringLiteral("webp"), QStringLiteral("bmp")
    };
    const QFileInfo info(path);
    return info.isFile() && extensions.contains(info.suffix().toLower());
}

TileLayout computeTileLayout(int width, int height, int maxTextureSize)
{
    TileLayout layout;
    layout.imageW = width;
    layout.imageH = height;
    if (width <= 0 || height <= 0)
        return layout;

    const int maxTexture = qMax(64, maxTextureSize);
    const int pad = kTilePadding;

    if (width + 2 * pad <= maxTexture && height + 2 * pad <= maxTexture) {
        layout.cols = 1;
        layout.rows = 1;
        layout.tileW = width;
        layout.tileH = height;
    } else {
        int maxContent = qMin(maxTexture - 2 * pad, kMaxTileContent);
        if (maxContent < 1) {
            // Extremely small GL limit: fall back to unpadded tiles.
            layout.pad = 0;
            maxContent = qMax(1, maxTexture);
        }
        const qint64 maxContent64 = maxContent;
        layout.cols = int((qint64(width) + maxContent64 - 1) / maxContent64);
        layout.rows = int((qint64(height) + maxContent64 - 1) / maxContent64);
        layout.cols = qMax(1, layout.cols);
        layout.rows = qMax(1, layout.rows);
        layout.tileW = int((qint64(width) + layout.cols - 1) / layout.cols);
        layout.tileH = int((qint64(height) + layout.rows - 1) / layout.rows);
    }

    if (layout.pad == 0)
        layout.pad = pad;

    layout.layerW = layout.tileW + 2 * layout.pad;
    layout.layerH = layout.tileH + 2 * layout.pad;
    layout.layers = layout.cols * layout.rows;

    const qint64 baseBytes = qint64(layout.layers) * layout.layerW * layout.layerH * 4;
    layout.textureBytes = baseBytes + baseBytes / 3; // approximate mipmap storage
    return layout;
}

ImageLoadResult loadImageForGpu(const QString &path,
                                const ImageLoadSettings &settings,
                                const std::shared_ptr<std::atomic_bool> &cancel)
{
    ImageLoadResult result;
    QElapsedTimer timer;
    timer.start();

    if (wasCancelled(cancel)) {
        result.cancelled = true;
        return result;
    }

    const QFileInfo info(path);
    if (!info.exists() || !info.isFile()) {
        result.error = QStringLiteral("File not found: %1").arg(path);
        return result;
    }

    QImageReader reader(path);
    reader.setAutoTransform(false);
    if (!reader.canRead()) {
        result.error = QStringLiteral("Could not open \"%1\": %2.")
                           .arg(info.fileName(), readerErrorText(reader));
        return result;
    }

    const QSize sourceSize = reader.size();
    if (sourceSize.isValid() && !sourceSize.isEmpty()) {
        const QSize target = scaledSizeForBudget(sourceSize, settings);
        if (target != sourceSize)
            reader.setScaledSize(target);
    }

    if (wasCancelled(cancel)) {
        result.cancelled = true;
        return result;
    }

    QImage image = reader.read();
    if (image.isNull()) {
        result.error = QStringLiteral("Could not decode \"%1\": %2.")
                           .arg(info.fileName(), readerErrorText(reader));
        return result;
    }

    if (wasCancelled(cancel)) {
        result.cancelled = true;
        return result;
    }

    // Formats where the reader cannot report a size up front still need the
    // budget enforced after decoding.
    const QSize originalSize = sourceSize.isValid() && !sourceSize.isEmpty() ? sourceSize : image.size();
    if (settings.textureBudgetBytes > 0) {
        for (int i = 0; i < 8; ++i) {
            const TileLayout layout = computeTileLayout(image.width(), image.height(), settings.maxTextureSize);
            if (layout.textureBytes <= settings.textureBudgetBytes)
                break;
            double factor = std::sqrt(double(settings.textureBudgetBytes) / double(qMax<qint64>(1, layout.textureBytes)));
            factor = qBound(0.05, factor * 0.98, 0.95);
            const QSize next(qMax(1, int(std::lround(image.width() * factor))),
                             qMax(1, int(std::lround(image.height() * factor))));
            if (next == image.size())
                break;
            image = image.scaled(next, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        }
    }

    if (image.format() != QImage::Format_RGBA8888)
        image = image.convertToFormat(QImage::Format_RGBA8888);

    result.image = image;
    result.sourceSize = originalSize;
    result.layout = computeTileLayout(image.width(), image.height(), settings.maxTextureSize);
    result.decodeMs = timer.elapsed();
    return result;
}
