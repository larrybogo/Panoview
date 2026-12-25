#include "updater.h"
#include "version.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QVersionNumber>
#include <QTimer>
#include <QtDebug>

namespace {
constexpr int kCheckTimeoutMs = 30000;
constexpr int kDownloadTimeoutMs = 600000;

QString requestUserAgent()
{
    return QStringLiteral("PanoView/") + panoViewVersion();
}

QString releaseErrorForStatus(int status, QNetworkReply::NetworkError error)
{
    if (status == 404)
        return QStringLiteral("No published GitHub release is available. The repository may be private, "
                              "or no release has been published yet.");
    if (status == 403)
        return QStringLiteral("GitHub refused the update check (HTTP 403). The repository may be private "
                              "or its rate limit has been reached.");
    if (error != QNetworkReply::NoError)
        return QStringLiteral("Could not check for updates.");
    return {};
}
} // namespace

UpdateChecker::UpdateChecker(QObject *parent) : QObject(parent)
{
    m_network = new QNetworkAccessManager(this);
    m_network->setRedirectPolicy(QNetworkRequest::NoLessSafeRedirectPolicy);
}

QString UpdateChecker::repositoryUrl()
{
    const QString repo = qEnvironmentVariable("PANOVIEW_UPDATE_REPO", QStringLiteral("larrybogo/Panoview"));
    return QStringLiteral("https://github.com/") + repo;
}

QString UpdateChecker::releaseUrl(const UpdateInfo &info)
{
    if (!info.releaseUrl.isEmpty())
        return info.releaseUrl;
    return repositoryUrl() + QStringLiteral("/releases");
}

QUrl UpdateChecker::endpoint() const
{
    const QString overrideUrl = qEnvironmentVariable("PANOVIEW_UPDATE_URL");
    if (!overrideUrl.isEmpty())
        return QUrl(overrideUrl);
    return QUrl(QStringLiteral("https://api.github.com/repos/%1/releases/latest")
                    .arg(qEnvironmentVariable("PANOVIEW_UPDATE_REPO", QStringLiteral("larrybogo/Panoview"))));
}

void UpdateChecker::checkForUpdates()
{
    if (m_reply) {
        m_reply->abort();
        m_reply->deleteLater();
        m_reply = nullptr;
    }

    QNetworkRequest request(endpoint());
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setHeader(QNetworkRequest::UserAgentHeader, requestUserAgent());
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);

    QNetworkReply *reply = m_network->get(request);
    m_reply = reply;
    QTimer::singleShot(kCheckTimeoutMs, reply, [reply]() {
        reply->setProperty("panoviewTimedOut", true);
        reply->abort();
    });

    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        if (reply != m_reply) {
            reply->deleteLater();
            return;
        }
        m_reply = nullptr;

        const bool timedOut = reply->property("panoviewTimedOut").toBool();
        const QNetworkReply::NetworkError error = reply->error();
        const QString errorText = reply->errorString();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray payload = reply->readAll();
        reply->deleteLater();

        UpdateInfo info;
        info.currentVersion = panoViewVersion();

        if (error != QNetworkReply::NoError) {
            QString message;
            if (timedOut)
                message = QStringLiteral("The update check timed out.");
            else if (status == 404)
                message = releaseErrorForStatus(status, error);
            else if (status == 403)
                message = releaseErrorForStatus(status, error);
            else
                message = QStringLiteral("Could not check for updates: %1").arg(errorText);
            emit checkFinished(info, message);
            return;
        }

        QJsonParseError parseError{};
        const QJsonDocument document = QJsonDocument::fromJson(payload, &parseError);
        if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
            emit checkFinished(info, QStringLiteral("GitHub returned an unreadable release description."));
            return;
        }
        const QJsonObject release = document.object();
        if (release.value(QStringLiteral("draft")).toBool()) {
            emit checkFinished(info, QStringLiteral("No published GitHub release is available."));
            return;
        }

        info.tagName = release.value(QStringLiteral("tag_name")).toString();
        info.releaseName = release.value(QStringLiteral("name")).toString();
        if (info.releaseName.isEmpty())
            info.releaseName = info.tagName;
        info.releaseNotes = release.value(QStringLiteral("body")).toString();
        info.releaseUrl = release.value(QStringLiteral("html_url")).toString();

        const QRegularExpression packagePattern(
            QStringLiteral("^panoview[_-]([0-9]+(?:\\.[0-9]+)+)(?:[_-].*)?\\.deb$"),
            QRegularExpression::CaseInsensitiveOption);

        QVersionNumber bestVersion;
        QJsonObject bestAsset;
        QString bestName;
        for (const QJsonValue &value : release.value(QStringLiteral("assets")).toArray()) {
            const QJsonObject asset = value.toObject();
            const QString name = asset.value(QStringLiteral("name")).toString();
            const QRegularExpressionMatch match = packagePattern.match(name);
            if (!match.hasMatch())
                continue;
            const QVersionNumber version = QVersionNumber::fromString(match.captured(1));
            if (version.isNull())
                continue;
            if (bestVersion.isNull() || QVersionNumber::compare(version, bestVersion) > 0) {
                bestVersion = version;
                bestAsset = asset;
                bestName = name;
            }
        }

        if (bestVersion.isNull()) {
            emit checkFinished(info, QStringLiteral("The latest GitHub release has no installable .deb package."));
            return;
        }

        info.latestVersion = bestVersion.toString();
        info.assetName = bestName;
        info.assetUrl = QUrl(bestAsset.value(QStringLiteral("browser_download_url")).toString());
        info.assetSize = qint64(bestAsset.value(QStringLiteral("size")).toDouble());
        const QVersionNumber currentVersion = QVersionNumber::fromString(info.currentVersion);
        info.newer = QVersionNumber::compare(bestVersion, currentVersion) > 0;

        emit checkFinished(info, QString());
    });
}

void UpdateChecker::downloadUpdate(const UpdateInfo &info)
{
    if (info.assetUrl.isEmpty() || info.assetName.isEmpty()) {
        emit downloadFinished(QString(), QStringLiteral("The update has no release asset to download."));
        return;
    }

    const QString safeName = QFileInfo(info.assetName).fileName();
    if (safeName.isEmpty()) {
        emit downloadFinished(QString(), QStringLiteral("The update asset has no usable file name."));
        return;
    }

    QString cache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if (cache.isEmpty())
        cache = QDir::tempPath() + QStringLiteral("/panoview");
    const QDir directory(cache + QStringLiteral("/updates"));
    if (!directory.exists() && !directory.mkpath(QStringLiteral("."))) {
        emit downloadFinished(QString(), QStringLiteral("Could not create the update cache directory."));
        return;
    }
    const QString targetPath = directory.filePath(safeName);

    QNetworkRequest request(info.assetUrl);
    request.setHeader(QNetworkRequest::UserAgentHeader, requestUserAgent());
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);

    QNetworkReply *reply = m_network->get(request);
    QTimer::singleShot(kDownloadTimeoutMs, reply, [reply]() {
        reply->setProperty("panoviewTimedOut", true);
        reply->abort();
    });
    connect(reply, &QNetworkReply::downloadProgress, this,
            [this](qint64 received, qint64 total) { emit downloadProgress(received, total); });
    connect(reply, &QNetworkReply::finished, this, [this, reply, targetPath]() {
        const bool timedOut = reply->property("panoviewTimedOut").toBool();
        const QNetworkReply::NetworkError error = reply->error();
        const QString errorText = reply->errorString();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray payload = reply->readAll();
        reply->deleteLater();

        QString message;
        if (error != QNetworkReply::NoError) {
            if (timedOut)
                message = QStringLiteral("The update download timed out.");
            else if (status == 404)
                message = QStringLiteral("The update package is no longer available on GitHub.");
            else
                message = QStringLiteral("Could not download the update: %1").arg(errorText);
        } else if (status >= 400) {
            message = QStringLiteral("GitHub returned HTTP %1 while downloading the update.").arg(status);
        }
        if (!message.isEmpty()) {
            QFile::remove(targetPath);
            emit downloadFinished(QString(), message);
            return;
        }

        QSaveFile file(targetPath);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            emit downloadFinished(QString(), QStringLiteral("Could not open the update file for writing."));
            return;
        }
        if (file.write(payload) != payload.size()) {
            file.cancelWriting();
            emit downloadFinished(QString(), QStringLiteral("Could not write the update file."));
            return;
        }
        if (!file.commit()) {
            emit downloadFinished(QString(), QStringLiteral("Could not save the update file."));
            return;
        }
        emit downloadFinished(targetPath, QString());
    });
}

bool UpdateChecker::installPackage(const QString &packagePath, QString *errorMessage)
{
    if (errorMessage)
        errorMessage->clear();
    if (!QFileInfo::exists(packagePath)) {
        if (errorMessage)
            *errorMessage = QStringLiteral("The downloaded update file no longer exists.");
        return false;
    }

    const QString executable = QStandardPaths::findExecutable(QStringLiteral("pkexec"));
    if (executable.isEmpty()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Could not find pkexec. Install the package manually:\n"
                                           "sudo apt install --reinstall --allow-downgrades \"%1\"")
                                .arg(packagePath);
        }
        return false;
    }

    QProcess process;
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start(executable,
                  {QStringLiteral("apt"), QStringLiteral("install"), QStringLiteral("-y"),
                   QStringLiteral("--reinstall"), QStringLiteral("--allow-downgrades"), packagePath});
    if (!process.waitForStarted(10000)) {
        if (errorMessage)
            *errorMessage = QStringLiteral("Could not start the package installer: %1").arg(process.errorString());
        return false;
    }
    if (!process.waitForFinished(600000)) {
        process.kill();
        process.waitForFinished(2000);
        if (errorMessage)
            *errorMessage = QStringLiteral("The package installer did not finish in time.");
        return false;
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        const QString output = QString::fromUtf8(process.readAll()).trimmed();
        if (errorMessage) {
            *errorMessage = QStringLiteral("The package installer failed.\n\n%1").arg(output.right(500));
        }
        return false;
    }
    return true;
}
