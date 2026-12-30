#include <QUrl>
#pragma once

#include <QHash>
#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>

class AppCore;
class BrowserTab;
class BrowserWindow;
class QNetworkAccessManager;
class QNetworkReply;
class QTimer;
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
    void registerPage(const QString& extId, QWebEnginePage* page, bool background = false,BrowserTab* gestureTab = nullptr);
    void unregisterPage(QWebEnginePage* page);
    bool isBackgroundPage(QWebEnginePage* page) const;

private:
    struct PageEntry {
        QPointer<QWebEnginePage> page;
        QString extId;
        bool background = false;
        QPointer<BrowserTab> gestureTab;
        QUrl gestureUrl;
    };
    struct Background {
        QPointer<QWebEngineProfile> profile;
        QPointer<QWebEnginePage> page;
        QString extId;
    };
    struct Pending {
        QPointer<QWebEnginePage> sender;
        QString reqId;
        bool contentWorld = false;
    };
    struct ContentPending {
        QPointer<QWebEnginePage> sender;
        QString reqId;
        QString extId;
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
    void handleContentReply(QWebEnginePage* source, const QJsonObject& o);
    void handleApiMessage(QWebEnginePage* source, const QJsonObject& o);
    void handleApiAction(QWebEnginePage* source, const QString& extId, const QString& reqId,
                         const QString& action, const QJsonObject& params);
    void handleTabsAction(QWebEnginePage* source, const QString& extId, const QString& reqId,
                          const QString& action, const QJsonObject& params);
    void handleWindowsAction(QWebEnginePage* source, const QString& extId, const QString& reqId,
                             const QString& action, const QJsonObject& params);
    void handleScriptingAction(QWebEnginePage* source, const QString& extId, const QString& reqId,
                               const QString& action, const QJsonObject& params);
    void handleFetchMessage(QWebEnginePage* source, const QJsonObject& o);
    void handleFetchAbort(QWebEnginePage* source, const QJsonObject& o);
    void replyFetch(QWebEnginePage* page, const QString& reqId, const QJsonObject& result);
    void broadcastStorage(const QString& extId, const QJsonObject& storage, QWebEnginePage* except);
    void updateProxyCredentials(const QString& extId);
    void sendJs(QWebEnginePage* page, const QString& js);
    void sendJsInWorld(QWebEnginePage* page, const QString& js, quint32 worldId);
    void replyProxy(QWebEnginePage* page, const QString& reqId, const QJsonValue& value);
    void replyApi(QWebEnginePage* page, const QString& reqId, const QJsonValue& result,
                  const QString& error = QString());
    QJsonObject proxyCredentials(const QString& extId) const;
    QString pendingKey(QWebEnginePage* page, const QString& reqId) const;
    QString messageExtId(QWebEnginePage* source, const QString& claimed) const;

    qint64 tabId(BrowserTab* tab);
    qint64 windowId(BrowserWindow* window);
    BrowserTab* findTab(qint64 id) const;
    BrowserWindow* findWindow(qint64 id) const;
    BrowserWindow* focusedWindow() const;
    BrowserTab* tabForPage(QWebEnginePage* page) const;
    QJsonObject tabObject(BrowserTab* tab, const QString& extId = {}) const;
    QJsonObject windowObject(BrowserWindow* window, bool withTabs = false,const QString& extId = {}) const;
    QList<BrowserTab*> allTabs() const;
    void pollEvents();
    bool canScriptTab(const QString& id, BrowserTab* tab, QWebEnginePage* source, bool modern) const;
    bool canReadTab(const QString& id, const QUrl& url) const;
    QJsonObject redactTab(const QJsonObject& tab, const QString& id) const;
    void broadcastEvent(const QString& event, const QJsonArray& args, QWebEnginePage* except = nullptr);
    QString resolveScriptFiles(const QString& extId, const QJsonArray& files, QString* error) const;

    AppCore* m_core = nullptr;
    QList<PageEntry> m_pages;
    QList<Background> m_backgrounds;
    QHash<QString, QJsonObject> m_proxyValues;
    QHash<QString, QString> m_proxyPac;
    QHash<QString, Pending> m_pending;
    QHash<QString, ContentPending> m_contentPending;
    QHash<QString, QNetworkAccessManager*> m_networks;
    bool m_initialized = false;
    QHash<QString, FetchEntry> m_fetchReplies;

    QHash<BrowserTab*, qint64> m_tabIds;
    QHash<BrowserWindow*, qint64> m_windowIds;
    qint64 m_nextTabId = 1;
    qint64 m_nextWindowId = 1;
    QHash<qint64, QJsonObject> m_tabSnapshots;
    QHash<qint64, QJsonObject> m_windowSnapshots;
    QHash<qint64, QString> m_tabExtra; // serialized url|title|status snapshots for change events
    QHash<qint64, qint64> m_windowCurrentTab;
    qint64 m_focusedWindowId = 0;
    bool m_eventPollReady = false;
    mutable QPointer<BrowserWindow> m_lastFocusedWindow;
    QTimer* m_eventTimer = nullptr;
    quint64 m_seq = 0;
};
