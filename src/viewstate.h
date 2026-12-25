#pragma once

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QSaveFile>
#include <QString>
#include <algorithm>
#include <cmath>

// Viewing position associated with one panorama file. The data lives in a
// sidecar next to the image (<image>.view.json), which keeps it tied to the
// exact panorama even if the image is moved or renamed together with its
// sidecar. Writes are atomic so a crash cannot leave a corrupt file behind.
class ViewState {
public:
    static constexpr double kPi = 3.14159265358979323846;
    static constexpr double kHalfPi = 1.5707963267948966;
    static constexpr double kPitchLimit = kHalfPi - 0.01;
    static constexpr double kMinFov = 10.0;
    static constexpr double kMaxFov = 120.0;
    static constexpr double kDefaultFov = 90.0;
    static constexpr double kDefaultYaw = 0.0;
    static constexpr double kDefaultPitch = 0.0;
    static constexpr int kFormatVersion = 2;

    double yaw = kDefaultYaw;
    double pitch = kDefaultPitch;
    double fov = kDefaultFov;

    static QString stateFilePath(const QString &imagePath)
    {
        return imagePath + QStringLiteral(".view.json");
    }

    static double wrapYaw(double value)
    {
        if (!std::isfinite(value))
            return kDefaultYaw;
        value = std::fmod(value + kPi, 2.0 * kPi);
        if (value < 0.0)
            value += 2.0 * kPi;
        return value - kPi;
    }

    static double clampPitch(double value)
    {
        if (!std::isfinite(value))
            return kDefaultPitch;
        return std::clamp(value, -kPitchLimit, kPitchLimit);
    }

    static double clampFov(double value)
    {
        if (!std::isfinite(value))
            return kDefaultFov;
        return std::clamp(value, kMinFov, kMaxFov);
    }

    bool save(const QString &imagePath, int imageWidth = 0, int imageHeight = 0) const
    {
        if (imagePath.isEmpty())
            return false;

        QJsonObject obj;
        obj[QStringLiteral("version")] = kFormatVersion;
        obj[QStringLiteral("yaw")] = wrapYaw(yaw);
        obj[QStringLiteral("pitch")] = clampPitch(pitch);
        obj[QStringLiteral("fov")] = clampFov(fov);
        if (imageWidth > 0)
            obj[QStringLiteral("imageWidth")] = imageWidth;
        if (imageHeight > 0)
            obj[QStringLiteral("imageHeight")] = imageHeight;

        QSaveFile file(stateFilePath(imagePath));
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
            return false;
        const QByteArray payload = QJsonDocument(obj).toJson(QJsonDocument::Indented);
        if (file.write(payload) != payload.size()) {
            file.cancelWriting();
            return false;
        }
        return file.commit();
    }

    bool load(const QString &imagePath)
    {
        if (imagePath.isEmpty())
            return false;

        QFile file(stateFilePath(imagePath));
        if (!file.open(QIODevice::ReadOnly))
            return false;

        QJsonParseError parseError{};
        const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
        if (parseError.error != QJsonParseError::NoError || !doc.isObject())
            return false;

        const QJsonObject obj = doc.object();
        const QJsonValue yawValue = obj.value(QStringLiteral("yaw"));
        const QJsonValue pitchValue = obj.value(QStringLiteral("pitch"));
        const QJsonValue fovValue = obj.value(QStringLiteral("fov"));
        if (!yawValue.isDouble() || !pitchValue.isDouble() || !fovValue.isDouble())
            return false;

        const double y = yawValue.toDouble();
        const double p = pitchValue.toDouble();
        const double f = fovValue.toDouble();
        if (!std::isfinite(y) || !std::isfinite(p) || !std::isfinite(f))
            return false;

        yaw = wrapYaw(y);
        pitch = clampPitch(p);
        fov = clampFov(f);
        return true;
    }
};
