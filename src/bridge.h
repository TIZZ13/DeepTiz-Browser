#pragma once

#include "aiattachmenttransfer.h"
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QUrl>
#include <QVariant>
#include <QVariantList>
#include <QVariantMap>

class AppCore;
class BrowserTab;
class QWebEnginePage;
class QWebEngineProfile;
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
    ~PageBridge() override;

    Q_INVOKABLE QVariantMap getState();
    Q_INVOKABLE QVariantMap setSetting(const QString& key, const QVariant& value);
    Q_INVOKABLE void openPasswordManager();
    Q_INVOKABLE QVariantMap applyPrivacyPreset(const QString& name);
    Q_INVOKABLE QVariantMap resetSettings();
    Q_INVOKABLE QVariantMap chooseWallpaper();
    Q_INVOKABLE QString getWallpaperDataUrl();
    Q_INVOKABLE QVariantMap importFirefoxCookies();
    Q_INVOKABLE QVariantMap finishOnboarding();
    Q_INVOKABLE QVariantMap finishFirstRunSetup();
    Q_INVOKABLE bool isDefaultBrowser();
    Q_INVOKABLE void requestDefaultBrowserStatus();
    Q_INVOKABLE QVariantMap makeDefaultBrowser();
    Q_INVOKABLE QVariantMap defaultGuideInfo();
    Q_INVOKABLE QVariantMap exportBookmarksFile();
    Q_INVOKABLE QVariantMap importBookmarksFile();
    Q_INVOKABLE QVariantMap exportSettingsFile();
    Q_INVOKABLE QVariantMap importSettingsFile();

    Q_INVOKABLE void submitInput(const QString& text);
    Q_INVOKABLE void search(const QString& query);
    Q_INVOKABLE void openUrl(const QString& url);
    Q_INVOKABLE void openStartLink(const QString& url);
    bool hasStartWork() const;
    Q_INVOKABLE void openUrlInNewTab(const QString& url, bool background);
    Q_INVOKABLE void retry();
    Q_INVOKABLE void goBack();

    Q_INVOKABLE bool isBookmarked(const QString& url);
    Q_INVOKABLE bool toggleBookmark(const QString& url, const QString& title);
    Q_INVOKABLE QVariantList getBookmarks();
    Q_INVOKABLE QVariantList getStartUpdates();
    Q_INVOKABLE bool openStartUpdate(const QString&id);
    Q_INVOKABLE bool dismissStartUpdate(const QString&id);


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

    Q_INVOKABLE QString askAi(const QString& question);
    Q_INVOKABLE QVariantMap pickAiAttachment();
    Q_INVOKABLE QVariantMap setAiAttachmentData(const QString& name, const QString& mime, const QString& base64);
    Q_INVOKABLE QString beginAiAttachmentTransfer(const QString& name,const QString& mime,int bytes);
    Q_INVOKABLE QVariantMap appendAiAttachmentTransfer(const QString& transferId,const QString& base64);
    Q_INVOKABLE void cancelAiAttachmentTransfer(const QString& transferId);
    Q_INVOKABLE void clearAiAttachment();

    Q_INVOKABLE bool copyTextToClipboard(const QString& text);

signals:
    void defaultBrowserResult(const QVariantMap& result);
    void defaultBrowserVerified(bool yes);
    void settingsChanged(const QVariantMap& state);
    void extensionsChanged();
    void bookmarkUpdatesChanged();
    void startUpdatesChanged();
    void extensionInstalled(const QString& id, const QString& name);
    void extensionError(const QString& message);
    void updateStatusChanged(const QVariantMap& state);
    void aiAnswerReady(const QString& requestId, const QString& answer, const QString& error);
    void aiAnswerUpdate(const QString& requestId, const QString& text);

private:
    bool m_defaultBusy=false, m_defaultStatusBusy=false;
    bool allowed() const;
    QVariantMap state() const;
    BrowserWindow* ownerWindow() const;
    void pollAi();
    void cleanupAi();
    void releaseAiWebContext();
    void failAi(const QString& error);
    void handleAiBlocked();
    void submitGoogleQuery();
    void openAiModeTab();
    QVariantMap storeAiAttachment(const QString& name, const QString& mime, const QByteArray& data);
    void resetAiAttachmentTransfer();
    bool hasAiPendingAttachment() const;
    void clearAiPendingAttachment();
    void clearAiActiveAttachment();
    void uploadAiAttachment();
    void pollAiAttachmentUpload();
    void submitAttachedQuery();
    void pollAiAttachmentSubmit();

    AppCore* m_core = nullptr;
    BrowserTab* m_tab = nullptr;
    QWebEnginePage* m_page = nullptr;
    BrowserWindow* m_window = nullptr;
    QWebEnginePage* m_aiPage = nullptr;
    QWebEngineProfile* m_aiProfile = nullptr;
    class QTimer* m_aiPollTimer = nullptr;
    class QTimer* m_aiTimeoutTimer = nullptr;
    QString m_aiReq;
    QString m_aiQuery;
    QString m_aiOriginalQuestion;
    QString m_aiLastText;
    QUrl m_aiSearchUrl;
    int m_aiStable = 0;
    int m_aiPolls = 0;
    QPointer<QWebEnginePage> m_aiPollingPage;
    int m_aiSeq = 0;
    int m_aiStage = 0;
    int m_aiSubmitTries = 0;
    int m_aiWaitSearchPolls = 0;
    int m_aiUnavailablePolls = 0;
    bool m_aiIdentityMode = false;
    bool m_aiAiModeTried = false;
    QJsonObject m_aiMemory;
    QJsonObject m_aiPrivateMemory;
    bool m_aiPrivateAi = false;
    bool m_aiSwearThisTurn = false;
    dt::AiAttachmentTransfer m_aiTransfer;
    class QTimer* m_aiTransferTimer = nullptr;
    QString m_aiPendName;
    QString m_aiPendMime;
    QString m_aiPendKind;
    QString m_aiPendText;
    QByteArray m_aiPendData;
    QString m_aiAttachName;
    QString m_aiAttachMime;
    QByteArray m_aiAttachData;
    bool m_aiAttachUpload = false;
    bool m_aiAttachInjected = false;
    bool m_aiAttachUploaded = false;
    bool m_aiAttachSubmitted = false;
    bool m_aiAttachSearchSeen = false;
    int m_aiAttachTries = 0;
    int m_aiAttachPolls = 0;
    int m_aiAttachSubmitTries = 0;
    int m_aiAttachSubmitPolls = 0;
    QString m_aiHomeUrl;
    bool m_aiAttachSubmitPending = false;
    int m_aiBlockRetries = 0;
    bool m_aiRetryScheduled = false;
};
