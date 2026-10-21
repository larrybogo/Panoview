#pragma once
#include <QJsonObject>
#include <QFile>
#include <QJsonDocument>
#include <QString>

class ViewState {
public:
    double yaw = 0.0;
    double pitch = 0.0;
    double fov = 90.0;

    bool save(const QString &imagePath) const {
        QJsonObject obj;
        obj["yaw"] = yaw;
        obj["pitch"] = pitch;
        obj["fov"] = fov;
        QFile file(imagePath + ".view.json");
        if (!file.open(QIODevice::WriteOnly)) return false;
        file.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
        return true;
    }

    bool load(const QString &imagePath) {
        QFile file(imagePath + ".view.json");
        if (!file.open(QIODevice::ReadOnly)) return false;
        QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
        QJsonObject obj = doc.object();
        yaw = obj["yaw"].toDouble(yaw);
        pitch = obj["pitch"].toDouble(pitch);
        fov = obj["fov"].toDouble(fov);
        return true;
    }
};
