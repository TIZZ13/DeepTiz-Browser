#pragma once

#include <QObject>
#include <QJsonObject>
#include <QPointer>
#include <QString>
#include <QVariantMap>

class AppCore;
class QNetworkAccessManager;
class QNetworkReply;
class QTimer;

/*
 * Фоновый апдейтер: проверяет GitHub Releases, скачивает обновление для
 * текущей платформы, сверяет SHA-256 и устанавливает его по кнопке.
 */
class QFile;
class UpdateManager : public QObject
{
    Q_OBJECT
public:
    enum class Phase { Idle, Checking, UpToDate, Available, Downloading, Ready, Error, Disabled };
public:
    explicit UpdateManager(AppCore* core, QObject* parent = nullptr);
    ~UpdateManager() override;

    void start();
    void shutdown();

    QVariantMap state() const;
    void checkForUpdates(bool userInitiated = false);
    QVariantMap installUpdate();

    static quint32 versionCode(const QString& version);

signals:
    void statusChanged(const QVariantMap& state);

private:

    void setState(Phase phase, const QString& status = QString(), const QString& error = QString());
    void onReleaseReply(QNetworkReply* reply);
    void beginDownload();
    void onChecksumsReply(QNetworkReply* reply);
    void onAssetReply(QNetworkReply* reply);
    void onAssetProgress(qint64 received, qint64 total);
    void finishDownload();
    bool selectAsset(const QJsonObject& release, QString* name, QString* url, QString* error) const;
    bool isSystemInstall() const;
    QString platformAssetSuffix() const;
    void maybePromptInstall();
    void resetDownload();

    AppCore* m_core = nullptr;
    QNetworkAccessManager* m_nam = nullptr;
    QTimer* m_timer = nullptr;
    QPointer<QNetworkReply> m_reply;
    Phase m_phase = Phase::Idle;
    QString m_status;
    QString m_error;
    QString m_releaseUrl;
    QString m_latestVersion;
    QString m_latestTag;
    QString m_assetName;
    QString m_assetUrl;
    QString m_checksumsUrl;
    QString m_sha256Url;
    QString m_expectedSha;
    QString m_downloadPath;
    QByteArray m_downloadData;
    QFile* m_downloadFile = nullptr;
    QJsonObject m_release;
    qint64 m_received = 0;
    qint64 m_total = 0;
    bool m_userInitiated = false;
    bool m_downloading = false;
    bool m_readyPrompted = false;
};
