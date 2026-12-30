#pragma once

#include <QByteArray>
#include <QCache>
#include <QHash>
#include <QIcon>
#include <QList>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QUrl>
#include <QVariantMap>

namespace dt { class PasswordVault; class BookmarkUpdates; }
class AdBlocker;
class BookmarkStore;
class BrowserContext;
class BrowserTab;
class BrowserWindow;
class DownloadManager;
class ExtensionManager;
class ExtensionRuntime;
class FilterUpdater;
class HistoryStore;
class SearchHistoryStore;
class Settings;
class UpdateManager;
class Theme;

class AppCore : public QObject
{
    Q_OBJECT
public:
    explicit AppCore(QObject* parent = nullptr);
    ~AppCore() override;

    void start(const QStringList& args = {});
    void shutdown();

    dt::PasswordVault* passwords() const { return m_passwords; }
    Settings* settings() const { return m_settings; }
    Theme* theme() const { return m_theme; }
    HistoryStore* history() const { return m_history; }
    SearchHistoryStore* searchHistory() const { return m_searchHistory; }
    dt::BookmarkUpdates* bookmarkUpdates() const { return m_bookmarkUpdates; }
    void registerOpenUpdates(BrowserTab*);
    QVariantList startUpdates(BrowserWindow *owner) const;
    bool useStartUpdate(BrowserWindow *owner,const QString&id,bool open);
    void inspectBookmarkedPage(BrowserTab* tab, bool markRead);
    BookmarkStore* bookmarks() const { return m_bookmarks; }
    AdBlocker* adBlocker() const { return m_adBlocker; }
    FilterUpdater* filterUpdater() const { return m_filterUpdater; }
    DownloadManager* downloads() const { return m_downloads; }
    BrowserContext* persistentContext() const { return m_context; }
    ExtensionManager* extensions() const { return m_extensions; }
    ExtensionRuntime* extensionRuntime() const { return m_runtime; }
    UpdateManager* updateManager() const { return m_updates; }

    QUrl urlFromInput(const QString& input) const;
    QString searchUrl(const QString& query) const;
    bool isSearchInput(const QString& input) const;
    void recordSearch(const QString& query);
    QString downloadsDir() const;
    QVariantMap buildUiState();

    BrowserWindow* openWindow(const QStringList& urls = {}, bool privateMode = false, bool deferInitial = false);
    void openExternalArgs(const QStringList& args);
    void activateExistingWindow();
    const QList<BrowserWindow*>& windows() const { return m_windows; }
    void captureSession(BrowserWindow* window);
    void restartBrowser();
    bool isRestarting() const { return m_restarting; }

    // Per-site switches (session-only)
    bool isAdblockException(const QString& host) const;
    void setAdblockException(const QString& host, bool except);
    bool isJsDisabled(const QString& host) const;
    void setJsDisabled(const QString& host, bool disabled);

    // Data management
    void clearBrowsingData(const QString& scope);

    // Favicons (persisted per host in config/favicons)
    void saveFavicon(const QUrl& pageUrl, const QIcon& icon);
    QString faviconDataUrl(const QString& pageUrl) const;
    QIcon faviconForUrl(const QString& pageUrl) const;

    // One-time / manual transfer of Google & Yandex cookies from Firefox.
    int importFirefoxSearchCookies();

    void applyProxy();

signals:
    void startUpdatesChanged();
    void faviconChanged(const QString& host);

private slots:
    void onSettingChanged(const QString& key, const QVariant& value);

private:
    void cleanupPendingOnStart();
    void applyThemeToApp();
    void applyTypingSettingsLive();
    void applyFontSettingsLive();
    void applyLanguageSettingsLive();
    bool isPrivacyKey(const QString& key) const;
    void scheduleRuntimeRefresh();
    void runStartupWork();
    void ensurePersistentContext();
    void runRuntimeRefresh();
    QString faviconHost(const QString& pageUrl) const;
    QString faviconPath(const QString& host) const;
    QByteArray faviconPng(const QString& host) const;

    dt::PasswordVault* m_passwords = nullptr;
    Settings* m_settings = nullptr;
    Theme* m_theme = nullptr;
    HistoryStore* m_history = nullptr;
    SearchHistoryStore* m_searchHistory = nullptr;
    void syncBookmarkCandidates();
    void updateBookmarkSession();
    bool m_openUpdatesAllowed=false; quint64 m_updateOrder=0;
    struct TabNotice {QString id;quint64 order=0;};
    QHash<BrowserTab*,TabNotice> m_openNotices;

    dt::BookmarkUpdates* m_bookmarkUpdates = nullptr;
    BookmarkStore* m_bookmarks = nullptr;
    AdBlocker* m_adBlocker = nullptr;
    FilterUpdater* m_filterUpdater = nullptr;
    DownloadManager* m_downloads = nullptr;
    ExtensionManager* m_extensions = nullptr;
    ExtensionRuntime* m_runtime = nullptr;
    UpdateManager* m_updates = nullptr;
    BrowserContext* m_context = nullptr;

    QList<BrowserWindow*> m_windows;
    QSet<QString> m_adblockExceptions;
    QSet<QString> m_jsDisabledHosts;
    QStringList m_restoreUrls;
    bool m_restarting = false;
    bool m_started = false;
    bool m_startupWorkStarted = false;
    bool m_runtimeRefreshQueued = false;
    bool m_needContextRefresh = false;
    bool m_needAdblockReload = false;
    // PNG-кэш иконок по хосту с ограничением по памяти (8 МБ).
    mutable QCache<QString, QByteArray> m_faviconCache;
};
