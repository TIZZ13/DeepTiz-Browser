#pragma once

#include <QObject>
#include <QVariant>
#include <QVariantList>
#include <QVariantMap>

class AppCore;
class BrowserTab;
class QWebEnginePage;
class BrowserWindow;

/*
 * PageBridge is registered on every QWebEnginePage as the "deep" object of a
 * QWebChannel. Only internal deeptiz:// pages may call it: every invokable
 * checks the current page URL first, so remote sites can never reach browser
 * internals even though the channel object is technically present.
 */
class PageBridge : public QObject
{
    Q_OBJECT
public:
    PageBridge(AppCore* core, BrowserTab* tab, QWebEnginePage* page, QObject* parent = nullptr,
               BrowserWindow* window = nullptr);

    Q_INVOKABLE QVariantMap getState();
    Q_INVOKABLE QVariantMap setSetting(const QString& key, const QVariant& value);
    Q_INVOKABLE QVariantMap applyPrivacyPreset(const QString& name);
    Q_INVOKABLE QVariantMap resetSettings();
    Q_INVOKABLE QVariantMap chooseWallpaper();
    Q_INVOKABLE QString getWallpaperDataUrl();
    Q_INVOKABLE QVariantMap importFirefoxCookies();
    Q_INVOKABLE QVariantMap finishOnboarding();
    Q_INVOKABLE QVariantMap finishFirstRunSetup();
    Q_INVOKABLE bool isDefaultBrowser();
    Q_INVOKABLE QVariantMap makeDefaultBrowser();
    Q_INVOKABLE QVariantMap exportBookmarksFile();
    Q_INVOKABLE QVariantMap importBookmarksFile();
    Q_INVOKABLE QVariantMap exportSettingsFile();
    Q_INVOKABLE QVariantMap importSettingsFile();

    Q_INVOKABLE void submitInput(const QString& text);
    Q_INVOKABLE void search(const QString& query);
    Q_INVOKABLE void openUrl(const QString& url);
    Q_INVOKABLE void openUrlInNewTab(const QString& url, bool background);
    Q_INVOKABLE void retry();
    Q_INVOKABLE void goBack();

    Q_INVOKABLE bool isBookmarked(const QString& url);
    Q_INVOKABLE bool toggleBookmark(const QString& url, const QString& title);
    Q_INVOKABLE QVariantList getBookmarks();

    Q_INVOKABLE QVariantList getHistory(const QString& query, int limit);
    Q_INVOKABLE void removeHistory(double id);
    Q_INVOKABLE void clearHistory();

    Q_INVOKABLE QVariantList getSearchHistory(const QString& query, int limit);
    Q_INVOKABLE void removeSearchHistory(double id);
    Q_INVOKABLE void clearSearchHistory();

    Q_INVOKABLE QVariantList getDownloads();
    Q_INVOKABLE void pauseDownload(double id);
    Q_INVOKABLE void resumeDownload(double id);
    Q_INVOKABLE void cancelDownload(double id);
    Q_INVOKABLE void openDownload(double id);
    Q_INVOKABLE void openDownloadsFolder();
    Q_INVOKABLE void clearFinishedDownloads();
    Q_INVOKABLE void removeDownload(double id);

    Q_INVOKABLE void clearBrowsingData(const QString& scope);
    Q_INVOKABLE void updateFilterLists();
    Q_INVOKABLE void applyCustomFilters(const QString& text);
    Q_INVOKABLE void restartBrowser();

    Q_INVOKABLE QVariantList getExtensions();
    Q_INVOKABLE QVariantMap installExtensionFromFile();
    Q_INVOKABLE QVariantMap installExtensionFromStore(const QString& input);
    Q_INVOKABLE QVariantMap setExtensionEnabled(const QString& id, bool enabled);
    Q_INVOKABLE QVariantMap removeExtension(const QString& id);
    Q_INVOKABLE QVariantMap getUpdateState();
    Q_INVOKABLE void checkForUpdates();
    Q_INVOKABLE QVariantMap installUpdate();

signals:
    void settingsChanged(const QVariantMap& state);
    void extensionsChanged();
    void extensionInstalled(const QString& id, const QString& name);
    void extensionError(const QString& message);
    void updateStatusChanged(const QVariantMap& state);

private:
    bool allowed() const;
    QVariantMap state() const;
    BrowserWindow* ownerWindow() const;

    AppCore* m_core = nullptr;
    BrowserTab* m_tab = nullptr;
    QWebEnginePage* m_page = nullptr;
    BrowserWindow* m_window = nullptr;
};
