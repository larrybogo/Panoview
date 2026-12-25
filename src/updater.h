#pragma once

#include <QObject>
#include <QString>
#include <QUrl>

class QNetworkAccessManager;
class QNetworkReply;

struct UpdateInfo {
    QString currentVersion;
    QString latestVersion;
    QString tagName;
    QString releaseName;
    QString releaseNotes;
    QString releaseUrl;
    QString assetName;
    QUrl assetUrl;
    qint64 assetSize = 0;
    bool newer = false;
};

// Checks the project's GitHub Releases and downloads the matching .deb.
// The endpoint can be pointed at a local server with PANOVIEW_UPDATE_URL
// (and PANOVIEW_UPDATE_REPO) while testing.
class UpdateChecker : public QObject {
    Q_OBJECT
public:
    explicit UpdateChecker(QObject *parent = nullptr);
    void checkForUpdates();
    void downloadUpdate(const UpdateInfo &info);

    static QString repositoryUrl();
    static QString releaseUrl(const UpdateInfo &info);
    static bool installPackage(const QString &packagePath, QString *errorMessage);

signals:
    void checkFinished(const UpdateInfo &info, const QString &error);
    void downloadProgress(qint64 received, qint64 total);
    void downloadFinished(const QString &filePath, const QString &error);

private:
    QUrl endpoint() const;
    QNetworkReply *m_reply = nullptr;
    QNetworkAccessManager *m_network = nullptr;
};
