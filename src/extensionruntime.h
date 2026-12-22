#pragma once

#include <QHash>
#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>

class AppCore;
class QNetworkAccessManager;
class QNetworkReply;
class QWebEnginePage;
class QWebEngineProfile;

class ExtensionRuntime : public QObject
{
    Q_OBJECT
public:
    explicit ExtensionRuntime(AppCore* core, QObject* parent = nullptr);
    ~ExtensionRuntime() override;

    void initialize();
    bool handleConsoleBridge(QWebEnginePage* page, const QString& message);
    void registerPage(const QString& extId, QWebEnginePage* page, bool background = false);
    void unregisterPage(QWebEnginePage* page);
    bool isBackgroundPage(QWebEnginePage* page) const;

private:
    struct PageEntry {
        QPointer<QWebEnginePage> page;
        QString extId;
        bool background = false;
    };
    struct Background {
        QPointer<QWebEngineProfile> profile;
        QPointer<QWebEnginePage> page;
        QString extId;
    };
    struct Pending {
        QPointer<QWebEnginePage> sender;
        QString reqId;
    };
    struct FetchEntry {
        QPointer<QNetworkReply> reply;
        QPointer<QWebEnginePage> page;
        QString reqId;
    };

    void refreshBackgrounds();
    void startBackground(const QString& id);
    void stopBackground(const QString& id);
    PageEntry* entryFor(QWebEnginePage* page);
    void handleStorageMessage(QWebEnginePage* source, const QJsonObject& o);
    void handleProxyMessage(QWebEnginePage* source, const QJsonObject& o);
    void handleRuntimeMessage(QWebEnginePage* source, const QJsonObject& o);
    void handleRuntimeReply(QWebEnginePage* source, const QJsonObject& o);
    void handleFetchMessage(QWebEnginePage* source, const QJsonObject& o);
    void handleFetchAbort(QWebEnginePage* source, const QJsonObject& o);
    void replyFetch(QWebEnginePage* page, const QString& reqId, const QJsonObject& result);
    void broadcastStorage(const QString& extId, const QJsonObject& storage, QWebEnginePage* except);
    void updateProxyCredentials(const QString& extId);
    void sendJs(QWebEnginePage* page, const QString& js);
    void replyProxy(QWebEnginePage* page, const QString& reqId, const QJsonValue& value);
    QJsonObject proxyCredentials(const QString& extId) const;
    QString pendingKey(QWebEnginePage* page, const QString& reqId) const;

    AppCore* m_core = nullptr;
    QList<PageEntry> m_pages;
    QList<Background> m_backgrounds;
    QHash<QString, QJsonObject> m_proxyValues;
    QHash<QString, QString> m_proxyPac;
    QHash<QString, Pending> m_pending;
    QNetworkAccessManager* m_nam = nullptr;
    bool m_initialized = false;
    QHash<QString, FetchEntry> m_fetchReplies;
};
