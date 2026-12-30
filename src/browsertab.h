#pragma once

#include <QElapsedTimer>
#include <QIcon>
#include <QObject>
#include <QPoint>
#include <QPointF>
#include <QPointer>
#include <QString>
#include <QUrl>
#include <QVariantMap>
#include <QWebEngineContextMenuRequest>
#include <QWebEnginePage>
#include <QWebEngineView>

namespace dt { class PasswordPage; }
class AppCore;
class BrowserContext;
class BrowserWindow;
class PageBridge;
class Settings;
class QWebChannel;
class QTimer;
class QPointingDevice;

struct ContextMenuData {
    QUrl linkUrl;
    QString linkText;
    QUrl mediaUrl;
    int mediaType = 0;
    QString selectedText;
    bool editable = false;
    QUrl pageUrl;
    int editFlags = 0;
};

class BrowserPage : public QWebEnginePage
{
    Q_OBJECT
public:
    explicit BrowserPage(class BrowserTab* tab, QWebEngineProfile* profile);

    class BrowserTab* browserTab() const { return m_tab; }

protected:
    bool acceptNavigationRequest(const QUrl& url, NavigationType type, bool isMainFrame) override;
    void javaScriptConsoleMessage(QWebEnginePage::JavaScriptConsoleMessageLevel level, const QString& message, int lineNumber, const QString& sourceID) override;

private:
    class BrowserTab* m_tab = nullptr;
};

class BrowserView : public QWebEngineView
{
    Q_OBJECT
public:
    explicit BrowserView(Settings* settings = nullptr, QWidget* parent = nullptr);
    ~BrowserView() override;
    quint64 interactionSerial() const { return m_interactionSerial; }

signals:
    void activated();
    void zoomRequested(int steps);

protected:
    void contextMenuEvent(QContextMenuEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void focusInEvent(QFocusEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void cancelSmoothScroll();
    void dispatchSmoothStep(double dtSec);

    Settings* m_settings = nullptr;
    bool m_scalingWheel = false;
    quint64 m_interactionSerial = 0;
    double m_zoomAccum = 0.0;
    // Плавная прокрутка колёсиком: накапливаем дельту и рассылаем её
    // небольшими порциями на каждом кадре вместо резкого прыжка.
    QTimer* m_scrollTimer = nullptr;
    QElapsedTimer m_scrollClock;
    QPointer<QWidget> m_scrollTarget;
    double m_scrollPendingX = 0.0;
    double m_scrollPendingY = 0.0;
    QPointF m_scrollPos;
    QPointF m_scrollGlobalPos;
    Qt::MouseButtons m_scrollButtons = Qt::NoButton;
    Qt::KeyboardModifiers m_scrollModifiers = Qt::NoModifier;
    bool m_scrollInverted = false;
    Qt::MouseEventSource m_scrollSource = Qt::MouseEventNotSynthesized;
    const QPointingDevice* m_scrollDevice = nullptr;
};

class BrowserTab : public QObject
{
    Q_OBJECT
public:
    BrowserTab(AppCore* core, BrowserContext* context, BrowserWindow* window, const QUrl& initialUrl);
    ~BrowserTab() override;

    static QUrl resolveTarget(AppCore* core, const QUrl& url);

    BrowserWindow* browserWindow() const { return m_window; }
    AppCore* core() const { return m_core; }
    BrowserContext* context() const { return m_context; }
    bool isPrivate() const;

    QWebEngineView* view() const { return m_view; }
    QWebEnginePage* page() const { return m_page; }

    void ensureView(bool loadPending = true);
    void loadUrl(const QUrl& url);
    void ensureChannel();
    void detachChannel();
    void configurePasswordChannel(const QUrl& target);

    void goBack();
    void goForward();
    void reload();
    void reloadIgnoringCache();
    void retry();
    void stop();

    void findText(const QString& text, bool backward);
    void clearFind();

    void setZoomFactor(qreal f);
    qreal zoomFactor() const { return m_zoom; }
    void resetZoom();

    void applySiteOverrides();
    void applyTheme();

    void freeze();
    void activate();
    bool canDiscard() const;
    void discard();
    bool isDiscarded() const;
    qint64 frozenForMs() const;

    bool canReuseStart() const;
    quint64 startInteractionSerial() const { return m_view ? m_view->interactionSerial() : 0; }
    bool canGoBack() const;
    bool canGoForward() const;
    bool isLoading() const { return m_loading; }
    bool claimLocalComparison(const QUrl&u) {
        if (m_localResponseUrl!=u || m_localClaimed) return false;
        m_localClaimed=true; return true;
    }
    bool sharedPublicResponse() const { return m_localShared; }
    quint64 localDocumentId() const { return m_localDocumentId; }
    int progress() const { return m_progress; }

    QString urlString() const { return m_url.toString(); }
    QUrl url() const { return m_url; }
    QString title() const { return m_title; }
    QString displayTitle() const { return m_customTitle.isEmpty() ? m_title : m_customTitle; }
    QString customTitle() const { return m_customTitle; }
    bool hasCustomTitle() const { return !m_customTitle.isEmpty(); }
    void setCustomTitle(const QString& title);
    QVariantMap openUpdate() const;
    void acknowledgeOpenUpdate();
    void setOpenUpdatesAllowed(bool allowed);
    QIcon icon() const { return m_icon; }

signals:
    void viewCreated(QWebEngineView* view);
    void titleChanged(const QString& title);
    void urlChanged(const QUrl& url);
    void iconChanged(const QIcon& icon);
    void loadingChanged(bool loading);
    void progressChanged(int progress);
    void findResult(int total, int active);
    void userActivated();
    void zoomStepRequested(int steps);
    void openUpdateChanged();

private:
    friend class BrowserPage;
    bool handleOpenUpdateConsole(const QString&);
    bool maySampleOpenUpdate() const;
    void queueOpenUpdateSample();
    void sampleOpenUpdate();
    void consumeOpenSample(const QVariantMap&,const QUrl&,quint64,bool foreground);
    void stopOpenObservation(bool clearBaseline,bool stopRenderer);
    void applyJsPolicyForUrl(const QUrl& url);
    void showErrorPage(const QString& diagnostic = {});
    void finishFailedLoad();
    void onLoadFinished(bool ok);
    void onUrlChanged(const QUrl& url);
    void handleGoogleCookieMismatch();
    static QString initialTitle(const QUrl& url);

    AppCore* m_core = nullptr;
    BrowserContext* m_context = nullptr;
    BrowserWindow* m_window = nullptr;
    QWebEnginePage* m_page = nullptr;
    BrowserView* m_view = nullptr;
    QWebChannel* m_channel = nullptr;
    dt::PasswordPage* m_passwordPage = nullptr;
    PageBridge* m_bridge = nullptr;

    QUrl m_url;
    QUrl m_pendingUrl;
    QUrl m_requestedUrl;
    QUrl m_failedUrl;
    QString m_title;
    QString m_customTitle;
    QIcon m_icon;
    QUrl m_localResponseUrl; quint64 m_localDocumentId=0; bool m_localClaimed=false,m_localShared=false;
    bool m_openAllowed=false,m_openInFlight=false,m_openResponseShared=false,m_openRendererObserver=false;
    quint64 m_openGeneration=0,m_openLastDocument=0;
    QUrl m_openResponseUrl,m_openBaselineUrl;
    QString m_openToken;
    QVariantMap m_openSeen,m_openLatest,m_openNotice;
    QTimer* m_openSampleTimer=nullptr;
    QElapsedTimer m_openSampleClock;
    bool m_loading = false;
    int m_progress = 0;
    bool m_showingError = false;
    bool m_stopRequested = false;
    bool m_lastHttpStatusError = false;
    bool m_pendingFailure = false;
    QUrl m_pendingFailedUrl;
    QUrl m_googleAuthReturnUrl;
    bool m_googleCookieRecoveryInFlight = false;
    int m_googleCookieRecoveryAttempts = 0;
    int m_lastErrorDomain = 0;
    int m_lastErrorCode = 0;
    qint64 m_frozenSinceMs = 0;
    qreal m_zoom = 1.0;
};
