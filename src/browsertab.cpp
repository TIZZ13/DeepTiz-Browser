#include "internaldocument.h"
#include <QProcess>
#include <QStandardPaths>
#include "browsertab.h"
#include "passwordpage.h"
#include "passwordvault.h"
#include "extensionmanager.h"
#include "appcore.h"
#include "extensionruntime.h"
#include "bridge.h"
#include "browsercontext.h"
#include "browserwindow.h"
#include "settings.h"
#include "bookmarkupdates.h"
#include "stores.h"
#include "theme.h"
#include "util.h"
#include "i18n.h"

#include <QApplication>
#include <QContextMenuEvent>
#include <QFocusEvent>
#include <QMouseEvent>
#include <QPointingDevice>
#include <QTimer>
#include <QWheelEvent>
#include <cmath>
#include <QWidget>
#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QMessageBox>
#include <QPointer>
#include <QStackedWidget>
#include <QTimer>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QFile>
#include <QUuid>
#include <QRegularExpression>
#include <QWebEngineScript>
#include <QWebChannel>
#include <QWebEngineCertificateError>
#include <QWebEngineFindTextResult>
#include <QWebEngineFullScreenRequest>
#include <QWebEngineHistory>
#include <QWebEngineLoadingInfo>
#include <QWebEngineNewWindowRequest>
#include <QWebEnginePermission>
#include <QWebEngineProfile>
#include <QWebEngineSettings>
#include <QUrlQuery>

#include <cstdio>

#if defined(__GLIBC__)
#include <malloc.h>
#endif

namespace {

QString permissionText(QWebEnginePermission::PermissionType type)
{
    switch (type) {
    case QWebEnginePermission::PermissionType::MediaAudioCapture:
        return I18n::t(QStringLiteral("доступ к микрофону"));
    case QWebEnginePermission::PermissionType::MediaVideoCapture:
    case QWebEnginePermission::PermissionType::MediaAudioVideoCapture:
        return I18n::t(QStringLiteral("доступ к камере и микрофону"));
    case QWebEnginePermission::PermissionType::DesktopVideoCapture:
    case QWebEnginePermission::PermissionType::DesktopAudioVideoCapture:
        return I18n::t(QStringLiteral("доступ к экрану"));
    case QWebEnginePermission::PermissionType::MouseLock:
        return I18n::t(QStringLiteral("захват курсора мыши"));
    case QWebEnginePermission::PermissionType::Notifications:
        return I18n::t(QStringLiteral("показ уведомлений"));
    case QWebEnginePermission::PermissionType::Geolocation:
        return I18n::t(QStringLiteral("определение местоположения"));
    case QWebEnginePermission::PermissionType::ClipboardReadWrite:
        return I18n::t(QStringLiteral("доступ к буферу обмена"));
    case QWebEnginePermission::PermissionType::LocalFontsAccess:
        return I18n::t(QStringLiteral("доступ к локальным шрифтам"));
    default:
        return I18n::t(QStringLiteral("неизвестное разрешение"));
    }
}

} // namespace

/* ------------------------------- BrowserPage ------------------------------- */

namespace {
bool isDangerousExternalScheme(const QString& scheme)
{
    static const QStringList bad = {
        QStringLiteral("javascript"), QStringLiteral("data"), QStringLiteral("vbscript"),
        QStringLiteral("file"), QStringLiteral("view-source"), QStringLiteral("blob"),
        QStringLiteral("about"), QStringLiteral("chrome-error"), QStringLiteral("deeptiz"),
        QStringLiteral("ms-msdt"), QStringLiteral("search-ms"), QStringLiteral("ms-excel"),
        QStringLiteral("shell"), QStringLiteral("cmd"), QStringLiteral("powershell"),
        QStringLiteral("ws"), QStringLiteral("wss")
    };
    return bad.contains(scheme);
}

bool isAutoAuthScheme(const QString& scheme)
{
    // Только безопасные callback-схемы входа приложений, которые могут
    // приходить JS-редиректом после OAuth (например codex://).
    static const QStringList ok = {
        QStringLiteral("codex"), QStringLiteral("chatgpt"), QStringLiteral("claude"),
        QStringLiteral("gemini"), QStringLiteral("roblox-studio-auth"),
        QStringLiteral("vscode"), QStringLiteral("cursor"), QStringLiteral("obsidian")
    };
    return ok.contains(scheme);
}

bool shouldOpenExternalUrl(const QUrl& url, bool userGesture)
{
    const QString scheme = url.scheme().toLower();
    if (scheme.isEmpty() || isDangerousExternalScheme(scheme)) return false;
    if (!userGesture && !isAutoAuthScheme(scheme)) return false;
    static QString lastUrl;
    static qint64 lastMs = 0;
    const QString u = url.toString();
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (u == lastUrl && now - lastMs < 1500) return false;
    lastUrl = u;
    lastMs = now;
    return true;
}

void openExternalWithFallback(const QUrl& url)
{
#ifdef Q_OS_LINUX
    const QString xdg = QStandardPaths::findExecutable(QStringLiteral("xdg-open"));
    if (!xdg.isEmpty()) {
        if (qEnvironmentVariableIsSet("DEEPTIZ_DEBUG"))
            std::fprintf(stderr, "[DeepTiz] external xdg-open: %s\n", qPrintable(url.toString()));
        if (QProcess::startDetached(xdg, QStringList{url.toString()})) return;
    }
#endif
    if (qEnvironmentVariableIsSet("DEEPTIZ_DEBUG"))
        std::fprintf(stderr, "[DeepTiz] external QDesktopServices: %s\n", qPrintable(url.toString()));
    QDesktopServices::openUrl(url);
}
} // namespace

BrowserPage::BrowserPage(BrowserTab* tab, QWebEngineProfile* profile)
    : QWebEnginePage(profile, tab), m_tab(tab)
{
}

void BrowserPage::javaScriptConsoleMessage(QWebEnginePage::JavaScriptConsoleMessageLevel level,
                                          const QString& message, int lineNumber, const QString& sourceID)
{
    if (m_tab && m_tab->handleOpenUpdateConsole(message)) return;
    if (m_tab && m_tab->core() && m_tab->core()->extensionRuntime()
        && m_tab->core()->extensionRuntime()->handleConsoleBridge(this, message)) {
        return;
    }
    if (qEnvironmentVariableIsSet("DEEPTIZ_DEBUG")) {
        std::fprintf(stderr, "[DeepTiz] console(%d) %s (%s:%d)\n", int(level),
                     qPrintable(message), qPrintable(sourceID), lineNumber);
    }
}

bool BrowserPage::acceptNavigationRequest(const QUrl& url, NavigationType type, bool isMainFrame)
{
    const QString scheme = url.scheme().toLower();
    const QString currentScheme = this->url().scheme().toLower();
    const bool internalOrigin = currentScheme == QLatin1String("deeptiz")
                                || currentScheme == QLatin1String("about")
                                || currentScheme.isEmpty();
    const bool typed = type == NavigationTypeTyped;

    if (scheme == QLatin1String("http") || scheme == QLatin1String("https")) {
        if (isMainFrame && m_tab) m_tab->configurePasswordChannel(url);
        return true;
    }

    if (isMainFrame) {
        if (m_tab) m_tab->configurePasswordChannel(url);
        if (scheme == QLatin1String("deeptiz")) {
            if (!dt::isPrivilegedDocument(url)) return false;
            // Внутренние страницы открываются только из наших страниц/адресной строки
            // или как страница ошибки, но не удалённым сайтом.
            if (!internalOrigin && !typed && currentScheme != QLatin1String("chrome-error")) return false;
            return true;
        }
        if (scheme == QLatin1String("file") || scheme == QLatin1String("view-source")) {
            if (m_tab) m_tab->detachChannel();
            return typed;
        }
        if (scheme == QLatin1String("about")) {
            if (url.toString() == QLatin1String("about:blank")) return true;
            return typed;
        }
        if (scheme == QLatin1String("chrome-error")) {
            if (m_tab) m_tab->detachChannel();
            return true;
        }
        if (scheme == QLatin1String("blob")) {
            if (m_tab) m_tab->detachChannel();
            return internalOrigin || currentScheme == QLatin1String("http") || currentScheme == QLatin1String("https");
        }
        // Неизвестные/внешние схемы (mailto:, tel:, magnet:, OAuth redirects
        // like roblox-studio-auth:, codex://, chatgpt://) открываем через
        // системный обработчик. Это нужно и для JS-редиректов вида
        // window.location.href = "app://..." на страницах входа приложений.
        if (!scheme.isEmpty()) {
            const bool userGesture = typed || type == NavigationTypeLinkClicked;
            if (shouldOpenExternalUrl(url, userGesture)) {
                if (m_tab) m_tab->detachChannel();
                openExternalWithFallback(url);
            }
        }
        return false;
    }

    // Фреймы: только обычный веб, blob и about:blank/srcdoc.
    if (scheme == QLatin1String("about")) {
        const QString s = url.toString();
        return s == QLatin1String("about:blank") || s == QLatin1String("about:srcdoc");
    }
    if (scheme == QLatin1String("blob")) return true;
    return false;
}

/* ------------------------------- BrowserView ------------------------------- */

BrowserView::BrowserView(Settings* settings, QWidget* parent)
    : QWebEngineView(parent), m_settings(settings)
{
    setContextMenuPolicy(Qt::DefaultContextMenu);
    setAttribute(Qt::WA_TranslucentBackground, false);
    // Колёсико внутри WebEngine приходит в дочерний render-widget, поэтому
    // перехватываем его глобальным фильтром: масштабируем дельту и разбиваем
    // один щелчок на плавную серию кадров вместо резкого прыжка.
    m_scrollTimer = new QTimer(this);
    m_scrollTimer->setTimerType(Qt::PreciseTimer);
    m_scrollTimer->setInterval(8);
    connect(m_scrollTimer, &QTimer::timeout, this, [this]() {
        if (!m_scrollTarget) { cancelSmoothScroll(); return; }
        double dt = m_scrollClock.restart() / 1000.0;
        if (dt <= 0.0 || dt > 0.1) dt = 0.012;
        dispatchSmoothStep(dt);
    });
    if (qApp) qApp->installEventFilter(this);
}

BrowserView::~BrowserView()
{
    cancelSmoothScroll();
    if (qApp) qApp->removeEventFilter(this);
}

void BrowserView::cancelSmoothScroll()
{
    if (m_scrollTimer) m_scrollTimer->stop();
    m_scrollPendingX = 0.0;
    m_scrollPendingY = 0.0;
    m_scrollTarget = nullptr;
}

void BrowserView::dispatchSmoothStep(double dtSec)
{
    if (!m_scrollTarget) { cancelSmoothScroll(); return; }
    if (dtSec <= 0.0) dtSec = 0.012;
    const double tau = 0.130; // ~130 мс: мягкий разгон и заметное плавное торможение
    const double k = 1.0 - std::exp(-dtSec / tau);
    int stepX = int(qRound(m_scrollPendingX * k));
    int stepY = int(qRound(m_scrollPendingY * k));
    if (stepX == 0 && std::abs(m_scrollPendingX) >= 1.5) stepX = m_scrollPendingX > 0 ? 1 : -1;
    if (stepY == 0 && std::abs(m_scrollPendingY) >= 1.5) stepY = m_scrollPendingY > 0 ? 1 : -1;
    if (stepX == 0 && stepY == 0) {
        if (std::abs(m_scrollPendingX) < 1.5 && std::abs(m_scrollPendingY) < 1.5) cancelSmoothScroll();
        return;
    }
    // Не проскакиваем цель из-за округления.
    if ((m_scrollPendingX > 0 && stepX > m_scrollPendingX) || (m_scrollPendingX < 0 && stepX < m_scrollPendingX))
        stepX = int(std::trunc(m_scrollPendingX));
    if ((m_scrollPendingY > 0 && stepY > m_scrollPendingY) || (m_scrollPendingY < 0 && stepY < m_scrollPendingY))
        stepY = int(std::trunc(m_scrollPendingY));
    m_scrollPendingX -= stepX;
    m_scrollPendingY -= stepY;
    if (std::abs(m_scrollPendingX) < 0.01) m_scrollPendingX = 0.0;
    if (std::abs(m_scrollPendingY) < 0.01) m_scrollPendingY = 0.0;
    if (stepX != 0 || stepY != 0) {
        QWheelEvent ev(m_scrollPos, m_scrollGlobalPos, QPoint(), QPoint(stepX, stepY),
                       m_scrollButtons, m_scrollModifiers, Qt::NoScrollPhase, m_scrollInverted,
                       m_scrollSource, m_scrollDevice);
        m_scalingWheel = true;
        if (m_scrollTarget) QCoreApplication::sendEvent(m_scrollTarget, &ev);
        m_scalingWheel = false;
    }
    if (m_scrollPendingX == 0.0 && m_scrollPendingY == 0.0) {
        if (m_scrollTimer) m_scrollTimer->stop();
        m_scrollTarget = nullptr;
    }
}

bool BrowserView::eventFilter(QObject* watched, QEvent* event)
{
    // Reject a queued reuse if the user interacted after the renderer snapshot.
    switch (event->type()) {
    case QEvent::KeyPress: case QEvent::InputMethod: case QEvent::MouseButtonPress:
    case QEvent::TouchBegin: case QEvent::Drop:
        for (auto* w=qobject_cast<QWidget*>(watched);w;w=w->parentWidget())
            if (w==this) { ++m_interactionSerial; break; }
        break;
    default: break;
    }
    if (event->type() == QEvent::Wheel && m_settings && !m_scalingWheel) {
        QWidget* w = qobject_cast<QWidget*>(watched);
        bool mine = false;
        for (QWidget* p = w; p; p = p->parentWidget()) {
            if (p == this) { mine = true; break; }
        }
        if (mine) {
            auto* we = static_cast<QWheelEvent*>(event);
            if (we->modifiers() & Qt::ControlModifier) {
                // Ctrl+колесо — масштаб страницы как в Firefox: шаги по 120
                // единиц angleDelta, событие не пускаем во встроенный зум WebEngine.
                const int dy = we->angleDelta().y();
                if (dy != 0) {
                    m_zoomAccum += dy;
                    while (m_zoomAccum >= 120.0) { m_zoomAccum -= 120.0; emit zoomRequested(1); }
                    while (m_zoomAccum <= -120.0) { m_zoomAccum += 120.0; emit zoomRequested(-1); }
                }
                return true;
            }
            const int sens = qBound(25, m_settings->num(QStringLiteral("wheelSensitivity"), 100), 300);
            const qreal f = sens / 100.0;
            const bool smooth = m_settings->flag(QStringLiteral("smoothScrolling"));
            const bool trackpad = !we->pixelDelta().isNull() || we->phase() != Qt::NoScrollPhase;
            const QPoint angleDelta = we->angleDelta();

            if (smooth && !trackpad && (!angleDelta.isNull() || !we->pixelDelta().isNull())) {
                const double ax = angleDelta.x() * f;
                const double ay = angleDelta.y() * f;
                if (ax != 0.0 || ay != 0.0) {
                    m_scrollPendingX += ax;
                    m_scrollPendingY += ay;
                    m_scrollTarget = w;
                    m_scrollPos = we->position();
                    m_scrollGlobalPos = we->globalPosition();
                    m_scrollButtons = we->buttons();
                    m_scrollModifiers = we->modifiers();
                    m_scrollInverted = we->inverted();
                    m_scrollSource = we->source();
                    m_scrollDevice = we->pointingDevice();
                    if (!m_scrollTimer->isActive()) {
                        m_scrollClock.restart();
                        m_scrollTimer->start();
                    }
                    return true;
                }
            }

            if (!smooth) cancelSmoothScroll();
            if (sens != 100) {
                QPoint angle(qRound(angleDelta.x() * f), qRound(angleDelta.y() * f));
                QPoint pixel(qRound(we->pixelDelta().x() * f), qRound(we->pixelDelta().y() * f));
                if (angle.isNull() && pixel.isNull()) {
                    angle = angleDelta;
                    pixel = we->pixelDelta();
                }
                QWheelEvent scaled(we->position(), we->globalPosition(), pixel, angle,
                                   we->buttons(), we->modifiers(), we->phase(), we->inverted(),
                                   we->source(), we->pointingDevice());
                m_scalingWheel = true;
                QCoreApplication::sendEvent(watched, &scaled);
                m_scalingWheel = false;
                return true;
            }
            if (smooth && trackpad) {
                // Плавные жесты тачпада уже дробные — отдаём их WebEngine как есть.
                return QWebEngineView::eventFilter(watched, event);
            }
        }
    }
    return QWebEngineView::eventFilter(watched, event);
}

void BrowserView::mousePressEvent(QMouseEvent* event)
{
    emit activated();
    QWebEngineView::mousePressEvent(event);
}

void BrowserView::focusInEvent(QFocusEvent* event)
{
    emit activated();
    QWebEngineView::focusInEvent(event);
}

void BrowserView::contextMenuEvent(QContextMenuEvent* event)
{
    auto* p = qobject_cast<BrowserPage*>(page());
    if (!p || !p->browserTab() || !p->browserTab()->browserWindow()) {
        QWebEngineView::contextMenuEvent(event);
        return;
    }
    ContextMenuData d;
    if (QWebEngineContextMenuRequest* req = lastContextMenuRequest()) {
        d.linkUrl = req->linkUrl();
        d.linkText = req->linkText();
        d.mediaUrl = req->mediaUrl();
        d.mediaType = static_cast<int>(req->mediaType());
        d.selectedText = req->selectedText();
        d.editable = req->isContentEditable();
        d.pageUrl = page()->url();
        d.editFlags = static_cast<int>(req->editFlags());
    }
    p->browserTab()->browserWindow()->showPageContextMenu(p->browserTab(), event->globalPos(), d);
    event->accept();
}

/* -------------------------------- BrowserTab ------------------------------- */

BrowserTab::BrowserTab(AppCore* core, BrowserContext* context, BrowserWindow* window, const QUrl& initialUrl)
    : QObject(window), m_core(core), m_context(context), m_window(window)
{
    m_zoom = qBound(0.3, m_core->settings()->num(QStringLiteral("defaultZoom"), 100) / 100.0, 3.0);
    m_url = resolveTarget(m_core, initialUrl);
    m_pendingUrl = m_url;
    m_title = initialTitle(m_url);
}

void BrowserTab::setCustomTitle(const QString& title)
{
    const QString t = title.trimmed();
    if (m_customTitle == t) return;
    m_customTitle = t;
    emit titleChanged(displayTitle());
}

namespace {
constexpr char kOpenWatchSignal[] = "DeepTiz.open-tab-watch/";
constexpr int kOpenSampleIntervalMs = 6000;
QString openWatchScript(const char* resource)
{
    QFile file(QString::fromLatin1(resource));
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString{};
}
QString jsQuoted(const QString& value)
{
    // Serialize the entire value; never splice an unquoted origin/path/token.
    const QByteArray json=QJsonDocument(QJsonArray{value}).toJson(QJsonDocument::Compact);
    return QString::fromUtf8(json.mid(1,json.size()-2));
}
bool eligibleOpenUrl(const QUrl& u)
{
    return !dt::BookmarkUpdates::localKeyFor(u).isEmpty()
        || !dt::BookmarkUpdates::keyFor(u).isEmpty();
}
QString safeOpenLabel(const QVariant& value)
{
    if(value.metaType().id()!=QMetaType::QString)return {};
    QString text=value.toString().left(160);
    static const QRegularExpression controls(QStringLiteral(R"([\p{Cc}\p{Cf}])"));
    static const QRegularExpression letters(QStringLiteral(R"(\p{L})"));
    static const QRegularExpression personal(QStringLiteral(R"((?:[\w.+-]+@[\w.-]+\.[A-Za-z]{2,}|(?:\d[\s()-]*){10,}))"));
    text=text.replace(controls,QStringLiteral(" ")).simplified();
    if(text.size()<4||!letters.match(text).hasMatch()||personal.match(text).hasMatch())return {};
    return text;
}
QVariantMap safeOpenSample(const QVariant& raw)
{
    if(raw.metaType().id()!=QMetaType::QVariantMap)return {};
    const auto sample=raw.toMap();
    QVariantMap out;
    const auto title=safeOpenLabel(sample.value(QStringLiteral("title")));
    if(title.isEmpty())return {};
    out.insert(QStringLiteral("title"),title);
    const auto heading=safeOpenLabel(sample.value(QStringLiteral("heading")));
    if(!heading.isEmpty())out.insert(QStringLiteral("heading"),heading);
    static const QRegularExpression amountPattern(QStringLiteral(R"(^\d{1,10}(?:\.\d{1,4})?$)"));
    static const QRegularExpression currencyPattern(QStringLiteral("^[A-Z]{3}$"));
    const auto amount=sample.value(QStringLiteral("amount")).toString();
    const auto currency=sample.value(QStringLiteral("currency")).toString();
    if(amount.size()<=16&&currency.size()==3&&amountPattern.match(amount).hasMatch()&&currencyPattern.match(currency).hasMatch()){
        out.insert(QStringLiteral("amount"),amount);out.insert(QStringLiteral("currency"),currency);
    }
    return out;
}
} // namespace

QVariantMap BrowserTab::openUpdate() const
{
    if(!m_openAllowed||isPrivate()||m_showingError||m_openBaselineUrl!=m_url)return {};
    return m_openNotice;
}

void BrowserTab::acknowledgeOpenUpdate()
{
    m_openSeen=m_openLatest;
    if(m_openNotice.isEmpty())return;
    m_openNotice.clear();
    emit openUpdateChanged();
}

void BrowserTab::stopOpenObservation(bool clearBaseline,bool stopRenderer)
{
    const bool mayHaveObserver=!m_openToken.isEmpty()||m_openRendererObserver;
    ++m_openGeneration;
    m_openToken.clear();
    if(m_openSampleTimer)m_openSampleTimer->stop();
    m_openInFlight=false;
    m_openSampleClock.invalidate();
    if(stopRenderer&&mayHaveObserver&&m_page&&m_page->lifecycleState()==QWebEnginePage::LifecycleState::Active){
        m_page->runJavaScript(QStringLiteral("try { window.__deepTizOpenTabObserver?.stop(); delete window.__deepTizOpenTabObserver; } catch (_) {}"),QWebEngineScript::ApplicationWorld);
    }
    // A frozen renderer may retain its paused observer until ordinary activation.
    // No calls are made to that renderer while frozen or discarded.
    if(stopRenderer&&m_page&&m_page->lifecycleState()==QWebEnginePage::LifecycleState::Active)
        m_openRendererObserver=false;
    if(clearBaseline){
        m_openResponseUrl=QUrl();m_openResponseShared=false;
        m_openBaselineUrl=QUrl();m_openLastDocument=0;
        m_openSeen.clear();m_openLatest.clear();
    }
    if(!clearBaseline||m_openNotice.isEmpty())return;
    m_openNotice.clear();emit openUpdateChanged();
}

void BrowserTab::setOpenUpdatesAllowed(bool allowed)
{
    allowed=allowed&&!isPrivate();
    if(m_openAllowed==allowed)return;
    m_openAllowed=allowed;
    if(!allowed){
        stopOpenObservation(true,true);
        return;
    }
    // Re-enabling is deliberately not a retroactive fetch/refresh. A regular
    // successful page response can establish eligibility again.
    queueOpenUpdateSample();
}

bool BrowserTab::handleOpenUpdateConsole(const QString& message)
{
    if(!message.startsWith(QLatin1String(kOpenWatchSignal)))return false;
    // The text conveys no data. Only the exact random per-document token can
    // request an independently sampled/comparable snapshot.
    if(!m_openToken.isEmpty()&&message==m_openToken)queueOpenUpdateSample();
    return true; // Don't log tokens or route our private signal into extensions.
}

bool BrowserTab::maySampleOpenUpdate() const
{
    return m_openAllowed&&!isPrivate()&&m_page&&!m_loading&&!m_showingError
        &&m_page->lifecycleState()==QWebEnginePage::LifecycleState::Active
        &&!m_openResponseUrl.isEmpty()&&m_page->url()==m_openResponseUrl
        &&!m_core->isJsDisabled(m_openResponseUrl.host().toLower());
}

void BrowserTab::queueOpenUpdateSample()
{
    if(!maySampleOpenUpdate()||m_openInFlight)return;
    if(m_openSampleTimer&&m_openSampleTimer->isActive())return;
    if(!m_openSampleTimer){
        m_openSampleTimer=new QTimer(this);
        m_openSampleTimer->setSingleShot(true);
        m_openSampleTimer->setTimerType(Qt::CoarseTimer);
        connect(m_openSampleTimer,&QTimer::timeout,this,&BrowserTab::sampleOpenUpdate);
    }
    const int delay=m_openSampleClock.isValid()
        ?int(qMax<qint64>(0,kOpenSampleIntervalMs-m_openSampleClock.elapsed())):0;
    m_openSampleTimer->start(delay);
}

void BrowserTab::sampleOpenUpdate()
{
    if(!maySampleOpenUpdate()||m_openInFlight)return;
    static const QString sample=openWatchScript(":/scripts/bookmark-snapshot.js");
    static const QString watch=openWatchScript(":/scripts/open-tab-watch.js");
    if(sample.isEmpty()||watch.isEmpty())return;
    const auto u=m_openResponseUrl;
    auto script=watch;
    QString coarse=sample;
    const QString shared=m_openResponseShared?QStringLiteral("true"):QStringLiteral("false");
    coarse.replace(QStringLiteral("__DT_SHARED_PUBLIC__"),shared);
    m_openToken=QString::fromLatin1(kOpenWatchSignal)+QUuid::createUuid().toString(QUuid::WithoutBraces);
    script.replace(QStringLiteral("__DT_OPEN_COARSE__"),QStringLiteral("(")+coarse+QStringLiteral(")"));
    script.replace(QStringLiteral("__DT_OPEN_TOKEN__"),jsQuoted(m_openToken));
    script.replace(QStringLiteral("__DT_OPEN_SHARED__"),shared);
    script.replace(QStringLiteral("__DT_OPEN_PROVIDER__"),jsQuoted(dt::BookmarkUpdates::keyFor(u)));
    script.replace(QStringLiteral("__DT_OPEN_EXPECTED__"),jsQuoted(u.toString(QUrl::FullyEncoded)));
    const quint64 generation=m_openGeneration;
    const quint64 document=m_localDocumentId;
    const bool frontAtStart=m_window&&m_window->isTabVisibleInSplit(this);
    m_openSampleClock.start();
    m_openRendererObserver=true;
    m_openInFlight=true;
    QPointer<BrowserTab> self(this);
    m_page->runJavaScript(script,QWebEngineScript::ApplicationWorld,[self,u,generation,document,frontAtStart](const QVariant&raw){
        if(!self||self->m_openGeneration!=generation)return;
        self->m_openInFlight=false;
        if(!self->maySampleOpenUpdate()||self->m_openResponseUrl!=u||self->m_localDocumentId!=document)return;
        const auto data=safeOpenSample(raw);
        if(data.isEmpty()){
            // A form/auth widget or private markup may have appeared since the
            // last sample. Invalidate the card and the confidential baseline.
            self->stopOpenObservation(true,true);
            return;
        }
        const bool front=frontAtStart||(self->m_window&&self->m_window->isTabVisibleInSplit(self));
        self->consumeOpenSample(data,u,document,front);
    });
}

void BrowserTab::consumeOpenSample(const QVariantMap& data,const QUrl& u,quint64 document,bool foreground)
{
    const bool sameUrl=m_openBaselineUrl==u&&!m_openSeen.isEmpty();
    const bool newDocument=sameUrl&&m_openLastDocument!=document;
    const bool changedSinceLatest=m_openLatest!=data;
    m_openLatest=data;
    m_openLastDocument=document;
    if(!sameUrl){
        // First comparable visit is always quiet, including a background load.
        m_openBaselineUrl=u;m_openSeen=data;
        if(!m_openNotice.isEmpty()){m_openNotice.clear();emit openUpdateChanged();}
        return;
    }
    if(foreground&&!newDocument&&m_openNotice.isEmpty()){
        // Live foreground changes are already in view. Do not add a card for
        // them. A same-URL ordinary reload, however, can expose a real change.
        if(changedSinceLatest)m_openSeen=data;
        return;
    }
    const QString titleKey=QStringLiteral("title"),headingKey=QStringLiteral("heading");
    const auto oldAmount=m_openSeen.value(QStringLiteral("amount")).toString();
    const auto newAmount=data.value(QStringLiteral("amount")).toString();
    const auto currency=data.value(QStringLiteral("currency")).toString();
    QString kind,detail;
    if(!oldAmount.isEmpty()&&!newAmount.isEmpty()&&!currency.isEmpty()
        &&currency==m_openSeen.value(QStringLiteral("currency")).toString()&&oldAmount!=newAmount){
        kind=QStringLiteral("price");
        detail=oldAmount+QLatin1Char(' ')+currency+QStringLiteral(" \u2192 ")+newAmount+QLatin1Char(' ')+currency;
    }else{
        const auto change=[&](const QString& k){
            const auto prior=m_openSeen.value(k).toString();
            const auto current=data.value(k).toString();
            return !prior.isEmpty()&&!current.isEmpty()&&prior!=current ? current:QString{};
        };
        detail=change(headingKey);
        if(!detail.isEmpty())kind=headingKey;
        else{
            detail=change(titleKey);
            if(!detail.isEmpty())kind=titleKey;
        }
    }
    QVariantMap notice;
    if(!kind.isEmpty()&&!detail.isEmpty()){
        const QString host=QString::fromLatin1(QUrl::toAce(u.host())).left(253);
        if(!host.isEmpty())notice={{QStringLiteral("kind"),kind},{QStringLiteral("detail"),detail},{QStringLiteral("source"),host}};
    }
    // Identical mutations and reversions to the last acknowledged value must
    // not produce repeated cards. Keep at most one concrete notice per tab.
    if(m_openNotice!=notice){m_openNotice=notice;emit openUpdateChanged();}
}


BrowserTab::~BrowserTab()
{
    if (m_view) {
        if (auto* stack = qobject_cast<QStackedWidget*>(m_view->parentWidget())) {
            stack->removeWidget(m_view);
        }
        m_view->setParent(nullptr);
        delete m_view;
        m_view = nullptr;
    }
    if (m_page) {
        if (m_passwordPage) m_passwordPage->detach();
        m_page->disconnect(this);
        m_page->deleteLater();
        m_page = nullptr;
    }
}

QUrl BrowserTab::resolveTarget(AppCore* core, const QUrl& url)
{
    QUrl u = url;
    if (!u.isValid() || u.isEmpty()) u = QUrl(QStringLiteral("deeptiz://newtab"));
    if (u.scheme() == QLatin1String("deeptiz") && u.host() == QLatin1String("newtab")) {
        const QString custom = core->settings()->str(QStringLiteral("newTabCustomUrl")).trimmed();
        if (!custom.isEmpty() && custom.compare(QStringLiteral("deeptiz://newtab"), Qt::CaseInsensitive) != 0) {
            const QUrl resolved = core->urlFromInput(custom);
            if (resolved.isValid() && !resolved.isEmpty()) u = resolved;
        }
    }
    return u;
}

QString BrowserTab::initialTitle(const QUrl& url)
{
    if (url.scheme() == QLatin1String("deeptiz") && url.host() == QLatin1String("newtab")) {
        return I18n::t(QStringLiteral("Новая вкладка"));
    }
    const QString p = dt::prettyUrl(url);
    return p.isEmpty() ? I18n::t(QStringLiteral("Новая вкладка")) : p;
}

bool BrowserTab::isPrivate() const
{
    return m_context && m_context->isPrivate();
}

void BrowserTab::applyJsPolicyForUrl(const QUrl& url)
{
    if (!m_page) return;
    const QString scheme = url.scheme().toLower();
    if (scheme == QLatin1String("deeptiz") || scheme == QLatin1String("about")
        || scheme == QLatin1String("data") || scheme == QLatin1String("blob")) {
        m_page->settings()->setAttribute(QWebEngineSettings::JavascriptEnabled, true);
        return;
    }
    const QString host = url.host().toLower();
    const bool enabled = host.isEmpty() ? true : !m_core->isJsDisabled(host);
    m_page->settings()->setAttribute(QWebEngineSettings::JavascriptEnabled, enabled);
}

void BrowserTab::applySiteOverrides()
{
    if (!m_page) return;
    QUrl u = m_page->url();
    if (m_showingError || !u.isValid() || u.isEmpty() || u.scheme() == QLatin1String("chrome-error")) {
        u = m_url;
    }
    applyJsPolicyForUrl(u);
}

void BrowserTab::applyTheme()
{
    if (m_page) m_page->setBackgroundColor(m_core->theme()->colors().bgBase);
}

void BrowserTab::ensureChannel()
{
    if (m_channel || !m_page) return;
    if (m_passwordPage) m_passwordPage->detach();
    m_channel = new QWebChannel(m_page);
    m_bridge = new PageBridge(m_core, this, m_page, m_channel);
    m_channel->registerObject(QStringLiteral("deep"), m_bridge);
    m_page->setWebChannel(m_channel);
}

void BrowserTab::detachChannel()
{
    // Remote sites must never see window.qt / QWebChannel transport.
    if (!m_page || !m_channel) return;
    m_page->setWebChannel(nullptr);
    m_channel->disconnect(this);
    m_channel->deleteLater();
    m_channel = nullptr;
    m_bridge = nullptr;
}

void BrowserTab::configurePasswordChannel(const QUrl& target)
{
    if (!m_page) return;
    if (dt::isPrivilegedDocument(target)) {
        if (m_passwordPage) m_passwordPage->detach();
        return;
    }
    detachChannel();
    if (!m_passwordPage && !isPrivate() && m_core->passwords()->enabled()
        && !dt::passwordOrigin(target).isEmpty())
        m_passwordPage = new dt::PasswordPage(this,m_page,m_core->passwords());
    if (m_passwordPage) m_passwordPage->configure(target);
}

void BrowserTab::ensureView(bool loadPending)
{
    if (m_view || !m_context) return;

    m_page = new BrowserPage(this, m_context->profile());
    if (!isPrivate()) {
        connect(m_core->settings(), &Settings::changed, this, [this](const QString& key,const QVariant&) {
            if (key == QLatin1String("passwordManagerEnabled") && m_page)
                configurePasswordChannel(m_page->url());
        });
    }

    m_view = new BrowserView(m_core->settings());
    m_view->setPage(m_page);
    m_page->setBackgroundColor(m_core->theme()->colors().bgBase);
    m_view->setZoomFactor(m_zoom);
    connect(m_view, &BrowserView::activated, this, &BrowserTab::userActivated);
    connect(m_view, &BrowserView::zoomRequested, this, &BrowserTab::zoomStepRequested);

    // ---- page signals ----
    connect(m_page, &QWebEnginePage::titleChanged, this, [this](const QString& title) {
        if (m_showingError) return;
        const QString t = title.trimmed();
        if (!t.isEmpty() && t != m_title) {
            m_title = t;
            emit titleChanged(displayTitle());
        }
        queueOpenUpdateSample();
    });
    connect(m_page, &QWebEnginePage::urlChanged, this, &BrowserTab::onUrlChanged);
    connect(m_page, &QWebEnginePage::recommendedStateChanged, this, [this](QWebEnginePage::LifecycleState state) {
        // QtWebEngine рекомендует Discarded для фоновых вкладок почти сразу после
        // переключения. Если выгружать по этой рекомендации, каждая вкладка
        // перезагружается при возврате. Оставляем только заморозку (Frozen) и
        // выгружаем по таймеру длительного простоя в BrowserWindow.
        Q_UNUSED(state);
    });
    connect(m_page, &QWebEnginePage::lifecycleStateChanged, this,[this](QWebEnginePage::LifecycleState state){
        if(state!=QWebEnginePage::LifecycleState::Active)stopOpenObservation(false,false);
        else if(m_openAllowed)QTimer::singleShot(0,this,[this](){queueOpenUpdateSample();});
    });
    connect(m_page, &QWebEnginePage::iconChanged, this, [this](const QIcon& icon) {
        if (m_showingError) return;
        m_icon = icon;
        if (!icon.isNull() && m_page) m_core->saveFavicon(m_page->url(), icon);
        emit iconChanged(m_icon);
    });
    connect(m_page, &QWebEnginePage::loadStarted, this, [this]() {
        if (m_showingError) return;
        stopOpenObservation(false,true);
        m_openRendererObserver=false;
        m_openResponseUrl=QUrl();m_openResponseShared=false;
        if(!m_openNotice.isEmpty()){m_openNotice.clear();emit openUpdateChanged();}
        ++m_localDocumentId; m_localResponseUrl=QUrl(); m_localClaimed=false; m_localShared=false;
        m_loading = true;
        m_progress = 0;
        m_stopRequested = false;
        emit loadingChanged(true);
        emit progressChanged(0);
    });
    connect(m_page, &QWebEnginePage::loadProgress, this, [this](int p) {
        if (m_showingError) return;
        m_progress = p;
        emit progressChanged(p);
    });
    connect(m_page, &QWebEnginePage::loadFinished, this, [this](bool ok) {
        onLoadFinished(ok);
    });
    connect(m_page, &QWebEnginePage::loadingChanged, this, [this](const QWebEngineLoadingInfo& info) {
        if (info.status() == QWebEngineLoadingInfo::LoadStartedStatus) {
            // QtWebEngine may bypass acceptNavigationRequest for JS redirects
            // to external app schemes (window.location.href = "codex://...").
            const QString extScheme = info.url().scheme().toLower();
            if (!extScheme.isEmpty()
                && extScheme != QLatin1String("http") && extScheme != QLatin1String("https")
                && extScheme != QLatin1String("ws") && extScheme != QLatin1String("wss")
                && extScheme != QLatin1String("deeptiz") && extScheme != QLatin1String("about")
                && extScheme != QLatin1String("blob") && extScheme != QLatin1String("file")
                && extScheme != QLatin1String("view-source") && extScheme != QLatin1String("data")
                && extScheme != QLatin1String("javascript") && extScheme != QLatin1String("chrome-error")) {
                // Из loadingChanged открываем только известные auth-callback
                // схемы; остальные внешние протоколы — лишь по явному жесту.
                if (isAutoAuthScheme(extScheme) && shouldOpenExternalUrl(info.url(), false))
                    openExternalWithFallback(info.url());
            }
            m_lastHttpStatusError = false;
            m_lastErrorDomain = 0;
            m_lastErrorCode = 0;
        } else if (info.status() == QWebEngineLoadingInfo::LoadSucceededStatus) {
#if QT_VERSION >= QT_VERSION_CHECK(6,6,0)
            if(m_openAllowed&&!isPrivate()){
                const auto headers=info.responseHeaders();
                if(!info.isErrorPage()&&eligibleOpenUrl(info.url())&&dt::BookmarkUpdates::publicResponse(headers)){
                    m_openResponseUrl=info.url();m_openResponseShared=false;
                    for(auto it=headers.cbegin();it!=headers.cend();++it)if(it.key().toLower()=="cache-control"){
                        for(const auto& token:it.value().toLower().split(','))if(token.trimmed()=="public")m_openResponseShared=true;
                    }
                    QTimer::singleShot(0,this,[this](){queueOpenUpdateSample();});
                }else{stopOpenObservation(true,true);}
            }
            if(!isPrivate() && m_core->settings()->flag(QStringLiteral("bookmarkUpdates")) &&
                 !dt::BookmarkUpdates::localKeyFor(info.url()).isEmpty()){
                const auto headers=info.responseHeaders();
                if(dt::BookmarkUpdates::publicResponse(headers)){
                    m_localResponseUrl=info.url();
                    for(auto it=headers.cbegin();it!=headers.cend();++it)if(it.key().toLower()=="cache-control"){
                        for(const auto&token:it.value().toLower().split(','))if(token.trimmed()=="public")m_localShared=true;
                    }
                    QTimer::singleShot(0,this,[this](){m_core->inspectBookmarkedPage(this,m_window&&m_window->currentTab()==this);});
                }else{m_core->bookmarkUpdates()->compareLocal(info.url(),{},false);}
            }
#endif
        } else if (info.status() == QWebEngineLoadingInfo::LoadFailedStatus) {
            stopOpenObservation(true,true);
            m_lastErrorDomain = int(info.errorDomain());
            m_lastErrorCode = info.errorCode();
            m_lastHttpStatusError = (info.errorDomain() == QWebEngineLoadingInfo::HttpStatusCodeDomain
                                     || info.errorDomain() == QWebEngineLoadingInfo::HttpErrorDomain);
            if (m_pendingFailure) QTimer::singleShot(0, this, &BrowserTab::finishFailedLoad);
        } else if (info.status() == QWebEngineLoadingInfo::LoadStoppedStatus) {
            stopOpenObservation(true,true);
            m_lastErrorDomain = int(info.errorDomain());
            m_lastErrorCode = info.errorCode();
            m_lastHttpStatusError = false;
            if (m_pendingFailure) QTimer::singleShot(0, this, &BrowserTab::finishFailedLoad);
        }
        if (!qEnvironmentVariableIsSet("DEEPTIZ_DEBUG")) return;
        std::fprintf(stderr, "[DeepTiz] loading url=%s status=%d error=\"%s\" domain=%d code=%d\n",
                     qPrintable(info.url().toString()), int(info.status()),
                     qPrintable(info.errorString()), int(info.errorDomain()), info.errorCode());
    });
    connect(m_page, &QWebEnginePage::findTextFinished, this, [this](const QWebEngineFindTextResult& r) {
        emit findResult(r.numberOfMatches(), r.activeMatch());
    });
    connect(m_page, &QWebEnginePage::newWindowRequested, this, [this](QWebEngineNewWindowRequest& request) {
        if (m_window) m_window->handleNewWindowRequest(this, request);
    });
    connect(m_page, &QWebEnginePage::fullScreenRequested, this, [this](QWebEngineFullScreenRequest request) {
        if (m_window) m_window->handleFullScreenRequest(request);
    });
    connect(m_page, &QWebEnginePage::permissionRequested, this, [this](QWebEnginePermission permission) {
        if (!permission.isValid()) return;
        // Захват курсора мыши (Pointer Lock) для локальных страниц (игры, локальные инструменты) разрешаем сразу:
        // разрешение транзиентное, запрашивается только по жесту пользователя и снимается клавишей Esc.
        if (permission.permissionType() == QWebEnginePermission::PermissionType::MouseLock
            && dt::isLocalPageOrigin(permission.origin())) {
            permission.grant();
            return;
        }
        if (m_core->settings()->flag(QStringLiteral("denyPermissions"))) {
            permission.deny();
            return;
        }
        const QString origin = permission.origin().toString();
        const QString text = I18n::t(QStringLiteral("Сайт %1 запрашивает %2.\n\nРазрешить для этого сеанса?"))
                                 .arg(origin, permissionText(permission.permissionType()));
        const auto answer = QMessageBox::question(m_window, I18n::t(QStringLiteral("Запрос разрешения")), text,
                                                  QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer == QMessageBox::Yes) permission.grant();
        else permission.deny();
    });
    connect(m_page, &QWebEnginePage::certificateError, this, [this](QWebEngineCertificateError error) {
        if (qEnvironmentVariableIsSet("DEEPTIZ_DEBUG")) {
            std::fprintf(stderr, "[DeepTiz] Certificate error rejected: %s (%s)\n",
                         qPrintable(error.url().toString()), qPrintable(error.description()));
        }
        error.rejectCertificate();
    });
    connect(m_page, &QWebEnginePage::renderProcessTerminated, this,
            [this](QWebEnginePage::RenderProcessTerminationStatus status, int exitCode) {
        if (status == QWebEnginePage::NormalTerminationStatus) return;
        // Плановое освобождение памяти фоновой вкладки — не авария рендерера.
        if (m_page && m_page->lifecycleState() == QWebEnginePage::LifecycleState::Discarded) return;
        qWarning("[DeepTiz] Render process terminated: status=%d exit=%d", int(status), exitCode);
        if (m_showingError || !m_view) return;
        QUrl u = m_url;
        if (u.scheme() != QLatin1String("http") && u.scheme() != QLatin1String("https")) return;
        m_failedUrl = u;
        showErrorPage(QStringLiteral("RENDER_PROCESS (%1:%2)").arg(int(status)).arg(exitCode));
    });

    // ---- view context menu ----
    emit viewCreated(m_view);

    if (loadPending) {
        QUrl target = m_pendingUrl.isEmpty() ? m_url : m_pendingUrl;
        m_pendingUrl.clear();
        if (!target.isValid() || target.isEmpty()) target = QUrl(QStringLiteral("deeptiz://newtab"));
        m_url = target;
        m_requestedUrl = target;
        m_showingError = false;
        m_loading = false;
        m_progress = 0;
        m_pendingFailure = false;
        m_lastHttpStatusError = false;
        applyJsPolicyForUrl(target);
        m_view->setZoomFactor(m_zoom);
        if (dt::isPrivilegedDocument(target)) ensureChannel();
        else configurePasswordChannel(target);
        m_page->load(target);
        emit urlChanged(target);
    } else {
        applyJsPolicyForUrl(m_url);
    }
}

void BrowserTab::onUrlChanged(const QUrl& url)
{
    if (m_showingError) return;
    if (!url.isValid() || url.isEmpty()) return;
    if((!m_openBaselineUrl.isEmpty()&&m_openBaselineUrl!=url)
        ||(!m_openResponseUrl.isEmpty()&&m_openResponseUrl!=url))stopOpenObservation(true,true);
    const QString scheme = url.scheme().toLower();
    if (scheme == QLatin1String("chrome-error")) return;
    if (dt::isPrivilegedDocument(url)) ensureChannel();
    else configurePasswordChannel(url);

    const QString host = url.host().toLower();
    const bool accountsGoogle = host == QLatin1String("accounts.google.com");
    const bool cookieMismatch = accountsGoogle && url.path().startsWith(QLatin1String("/CookieMismatch"));
    if (accountsGoogle && !cookieMismatch) {
        // Start a fresh recovery budget only when the user enters Google sign-in
        // from elsewhere (not on redirects inside accounts.google.com or on our
        // own CookieMismatch retry, which used to loop forever).
        if (m_url.host().toLower() != QLatin1String("accounts.google.com"))
            m_googleCookieRecoveryAttempts = 0;
        m_googleAuthReturnUrl = url;
    }
    m_url = url;
    m_pendingUrl.clear();
    emit urlChanged(m_url);
    applySiteOverrides();
    if (cookieMismatch) handleGoogleCookieMismatch();
}

void BrowserTab::handleGoogleCookieMismatch()
{
    if (m_googleCookieRecoveryInFlight) return;
    if (m_googleCookieRecoveryAttempts >= 2) return;
    ++m_googleCookieRecoveryAttempts;
    m_googleCookieRecoveryInFlight = true;
    QUrl ret = m_googleAuthReturnUrl;
    if (!ret.isValid() || ret.isEmpty() || ret.host().toLower() != QLatin1String("accounts.google.com")
        || ret.path().startsWith(QLatin1String("/CookieMismatch"))) {
        ret = QUrl(QStringLiteral("https://accounts.google.com/ServiceLogin"));
    }
    QPointer<BrowserTab> self(this);
    if (m_context) {
        // Импортированные cookies Google дают поиск без капчи, но несовместимы с
        // новым входом. Снимаем только авторизационные cookies и повторяем вход.
        m_context->clearGoogleAuthCookies([self, ret]() {
            if (!self) return;
            if (self->m_page) self->loadUrl(ret);
            self->m_googleCookieRecoveryInFlight = false;
        });
    } else {
        m_googleCookieRecoveryInFlight = false;
    }
}

void BrowserTab::showErrorPage(const QString& diagnostic)
{
    stopOpenObservation(true,true);
    m_showingError = true;
    m_loading = false;
    m_progress = 0;
    m_stopRequested = false;
    m_title = I18n::t(QStringLiteral("Ошибка загрузки"));
    m_icon = QIcon();
    emit titleChanged(displayTitle());
    emit iconChanged(m_icon);
    emit loadingChanged(false);
    emit progressChanged(0);

    // Expose only a stable, local technical category and code for support.
    // Do not include Chromium's raw error message, request headers, or new logs.
    QString detail = diagnostic;
    if (detail.isEmpty() && (m_lastErrorCode || m_lastErrorDomain)) {
        const auto domain = static_cast<QWebEngineLoadingInfo::ErrorDomain>(m_lastErrorDomain);
        QString category = QStringLiteral("NETWORK_ERROR");
        if (m_lastErrorCode == -20 || m_lastErrorCode == -10)
            category = QStringLiteral("BLOCKED_OR_ACCESS_DENIED");
        else if (m_lastErrorCode == -7 || m_lastErrorCode == -118)
            category = QStringLiteral("CONNECTION_TIMED_OUT");
        else if (m_lastErrorCode == -130 || m_lastErrorCode == -111 || m_lastErrorCode == -127)
            category = QStringLiteral("PROXY_ERROR");
        else if (m_lastErrorCode == -106)
            category = QStringLiteral("NETWORK_OFFLINE");
        else if (domain == QWebEngineLoadingInfo::DnsErrorDomain || m_lastErrorCode == -105
                 || m_lastErrorCode == -137)
            category = QStringLiteral("DNS_ERROR");
        else if (domain == QWebEngineLoadingInfo::CertificateErrorDomain
                 || (m_lastErrorCode <= -200 && m_lastErrorCode > -300)
                 || m_lastErrorCode == -107)
            category = QStringLiteral("TLS_CERTIFICATE_ERROR");
        detail = QStringLiteral("%1 (%2:%3)").arg(category).arg(m_lastErrorDomain).arg(m_lastErrorCode);
    }
    QString errorUrl = QStringLiteral("deeptiz://error?url=")
                       + QString::fromLatin1(QUrl::toPercentEncoding(m_failedUrl.toString()));
    if (!detail.isEmpty()) errorUrl += QStringLiteral("&diagnostic=")
                       + QString::fromLatin1(QUrl::toPercentEncoding(detail));
    QTimer::singleShot(0, this, [this, errorUrl]() {
        if (m_page && m_showingError) {
            ensureChannel();
            m_page->load(QUrl(errorUrl));
        }
    });
}

void BrowserTab::onLoadFinished(bool ok)
{
    if (qEnvironmentVariableIsSet("DEEPTIZ_DEBUG")) {
        std::fprintf(stderr, "[DeepTiz] loadFinished ok=%d showingError=%d requested=%s pageUrl=%s\n",
                     ok ? 1 : 0, m_showingError ? 1 : 0, qPrintable(m_requestedUrl.toString()),
                     qPrintable(m_page ? m_page->url().toString() : QString()));
    }
    if (m_showingError) {
        // The internal error page itself finished loading.
        m_loading = false;
        emit loadingChanged(false);
        return;
    }

    m_loading = false;
    m_progress = ok ? 100 : 0;
    emit loadingChanged(false);

    if (ok) {
        const QUrl u = m_page ? m_page->url() : QUrl();
        QUrl actual;
        if (u.scheme() == QLatin1String("http") || u.scheme() == QLatin1String("https")) actual = u;
        else if (m_requestedUrl.scheme() == QLatin1String("http") || m_requestedUrl.scheme() == QLatin1String("https")) actual = m_requestedUrl;
        if (actual.isValid() && !actual.isEmpty()) {
            m_url = actual;
            if (!isPrivate()) { m_core->history()->addVisit(actual.toString(), m_title); m_core->inspectBookmarkedPage(this,m_window && m_window->currentTab()==this); }
        }
        m_requestedUrl.clear();
        m_failedUrl = QUrl();
        applySiteOverrides();
        queueOpenUpdateSample();
        return;
    }

    if (m_stopRequested) {
        m_requestedUrl.clear();
        m_lastHttpStatusError = false;
        return;
    }

    QUrl failed = m_requestedUrl;
    if (!failed.isValid() || failed.isEmpty()) {
        const QUrl pu = m_page ? m_page->url() : QUrl();
        if (pu.isValid() && !pu.isEmpty() && pu.scheme() != QLatin1String("deeptiz")
            && pu.scheme() != QLatin1String("chrome-error")) {
            failed = pu;
        } else {
            failed = m_url;
        }
    }

    // Решение об ошибке принимаем на следующем тике: QtWebEngine присылает
    // loadingChanged(LoadFailedStatus) уже после loadFinished(false), и только
    // оттуда известно, был ли это HTTP-ответ сервера (4xx/5xx) или сетевая ошибка.
    m_pendingFailedUrl = failed;
    m_pendingFailure = true;
    // loadingChanged(LoadFailedStatus) can be delivered a bit later than
    // loadFinished(false) on some platforms/Qt builds; wait a short while so
    // HTTP 4xx/5xx pages (Cloudflare challenges, 404, etc.) are never replaced
    // by our internal error page just because the signal arrived late.
    QTimer::singleShot(180, this, &BrowserTab::finishFailedLoad);
}

void BrowserTab::finishFailedLoad()
{
    if (!m_pendingFailure) return;
    m_pendingFailure = false;
    const QUrl failed = m_pendingFailedUrl;
    m_pendingFailedUrl = QUrl();
    m_requestedUrl.clear();

    if (m_lastErrorCode == -3 /* net::ERR_ABORTED */) {
        // Navigation was superseded or cancelled (redirect, new load, download).
        // Never turn that into an internal error page.
        m_failedUrl = QUrl();
        m_loading = false;
        applySiteOverrides();
        return;
    }

    if (m_lastHttpStatusError) {
        // HTTP 4xx/5xx — это настоящая страница сервера (капча, 404 и т. п.),
        // её нельзя подменять собственной страницей ошибки.
        m_lastHttpStatusError = false;
        m_failedUrl = QUrl();
        m_loading = false;
        m_progress = 100;
        emit progressChanged(100);
        const QUrl pu = m_page ? m_page->url() : QUrl();
        if (pu.isValid() && !pu.isEmpty() && pu.scheme() != QLatin1String("chrome-error")) {
            m_url = pu;
            emit urlChanged(m_url);
        }
        applySiteOverrides();
        return;
    }

    if (qEnvironmentVariableIsSet("DEEPTIZ_DEBUG")) {
        std::fprintf(stderr, "[DeepTiz] network failure -> error page: %s\n", qPrintable(failed.toString()));
    }
    if (failed.isValid() && !failed.isEmpty()
        && (failed.scheme() == QLatin1String("http") || failed.scheme() == QLatin1String("https")
            || failed.scheme() == QLatin1String("file"))) {
        m_failedUrl = failed;
        m_url = failed;
        showErrorPage();
    }
}

void BrowserTab::loadUrl(const QUrl& raw)
{
    const QUrl target = resolveTarget(m_core, raw);
    if (qEnvironmentVariableIsSet("DEEPTIZ_DEBUG")) {
        std::fprintf(stderr, "[DeepTiz] loadUrl: %s\n", qPrintable(target.toString()));
    }
    m_showingError = false;
    m_failedUrl = QUrl();
    m_stopRequested = false;
    m_pendingFailure = false;
    m_pendingFailedUrl = QUrl();
    m_lastHttpStatusError = false;
    m_requestedUrl = target;
    m_url = target;
    if (target.host().toLower() == QLatin1String("accounts.google.com")
        && !target.path().startsWith(QLatin1String("/CookieMismatch"))) {
        m_googleAuthReturnUrl = target;
        if (!m_googleCookieRecoveryInFlight) m_googleCookieRecoveryAttempts = 0;
    }

    if (dt::isPrivilegedDocument(target)) ensureChannel();
    else configurePasswordChannel(target);

    if (!m_view || !m_page) {
        m_pendingUrl = target;
        m_loading = false;
        m_progress = 0;
        m_title = initialTitle(target);
        m_icon = QIcon();
        emit urlChanged(m_url);
        emit titleChanged(m_title);
        emit iconChanged(m_icon);
        emit loadingChanged(false);
        return;
    }

    applyJsPolicyForUrl(target);
    emit urlChanged(m_url);
    m_page->load(target);
}

void BrowserTab::goBack()
{
    if (!m_page) return;
    if (m_showingError) {
        QWebEngineHistory* h = m_page->history();
        const QList<QWebEngineHistoryItem> back = h->backItems(2);
        m_showingError = false;
        m_failedUrl = QUrl();
        if (back.size() >= 2) {
            h->goToItem(back.at(1));
            return;
        }
        loadUrl(QUrl(QStringLiteral("deeptiz://newtab")));
        return;
    }
    if (m_page->history()->canGoBack()) {
        const QList<QWebEngineHistoryItem> items = m_page->history()->backItems(1);
        if (!items.isEmpty() && dt::isPrivilegedDocument(items.first().url())) ensureChannel();
        else configurePasswordChannel(items.isEmpty() ? QUrl() : items.first().url());
        m_page->history()->back();
    }
}

void BrowserTab::goForward()
{
    if (!m_page || m_showingError) return;
    if (m_page->history()->canGoForward()) {
        const QList<QWebEngineHistoryItem> items = m_page->history()->forwardItems(1);
        if (!items.isEmpty() && dt::isPrivilegedDocument(items.first().url())) ensureChannel();
        else configurePasswordChannel(items.isEmpty() ? QUrl() : items.first().url());
        m_page->history()->forward();
    }
}

void BrowserTab::reload()
{
    if (m_showingError) {
        retry();
        return;
    }
    if (!m_view || !m_page) {
        m_showingError = false;
        m_pendingUrl = m_url;
        ensureView(true);
        return;
    }
    m_page->triggerAction(QWebEnginePage::Reload);
}

void BrowserTab::reloadIgnoringCache()
{
    if (m_showingError) {
        retry();
        return;
    }
    if (m_page) m_page->triggerAction(QWebEnginePage::ReloadAndBypassCache);
    else reload();
}

void BrowserTab::retry()
{
    QUrl target = m_failedUrl;
    if (!target.isValid() || target.isEmpty()) target = m_url;
    if (!target.isValid() || target.isEmpty()) target = QUrl(QStringLiteral("deeptiz://newtab"));
    m_showingError = false;
    m_failedUrl = QUrl();
    loadUrl(target);
}

void BrowserTab::stop()
{
    if (!m_loading || !m_page || m_showingError) return;
    m_stopRequested = true;
    m_page->triggerAction(QWebEnginePage::Stop);
}

void BrowserTab::findText(const QString& text, bool backward)
{
    if (!m_page) return;
    if (text.isEmpty()) {
        m_page->findText(QString());
        emit findResult(0, -1);
        return;
    }
    QWebEnginePage::FindFlags flags;
    if (backward) flags |= QWebEnginePage::FindBackward;
    m_page->findText(text, flags);
}

void BrowserTab::clearFind()
{
    if (m_page) m_page->findText(QString());
}

void BrowserTab::setZoomFactor(qreal f)
{
    m_zoom = qBound(0.3, f, 3.0);
    if (m_view) m_view->setZoomFactor(m_zoom);
}

void BrowserTab::resetZoom()
{
    setZoomFactor(qBound(0.3, m_core->settings()->num(QStringLiteral("defaultZoom"), 100) / 100.0, 3.0));
}

bool BrowserTab::canReuseStart() const
{
    const auto isStart=[](const QUrl& u){
        return dt::isPrivilegedDocument(u) && u.host()==QLatin1String("newtab")
            && !u.hasQuery() && !u.hasFragment();
    };
    return !isPrivate() && !hasCustomTitle() && !m_loading && m_page && m_view && m_bridge &&
        isStart(m_url) && isStart(m_page->url()) && !canGoBack() && !canGoForward() && !m_bridge->hasStartWork();
}

bool BrowserTab::canGoBack() const
{
    if (!m_page) return false;
    if (m_showingError) return true;
    return m_page->history()->canGoBack();
}

bool BrowserTab::canGoForward() const
{
    if (!m_page || m_showingError) return false;
    return m_page->history()->canGoForward();
}

void BrowserTab::freeze()
{
    if (!m_page || m_loading || m_showingError) return;
    if (m_window && (m_window->isTabVisibleInSplit(this) || m_window->isPopupFlowTab(this))) return;
    if (m_page->recentlyAudible()) return;
    if (m_frozenSinceMs == 0) m_frozenSinceMs = QDateTime::currentMSecsSinceEpoch();
    if (m_page->lifecycleState() == QWebEnginePage::LifecycleState::Active) {
        stopOpenObservation(false,true);
        m_page->setLifecycleState(QWebEnginePage::LifecycleState::Frozen);
    }
}

bool BrowserTab::isDiscarded() const
{
    return m_page && m_page->lifecycleState() == QWebEnginePage::LifecycleState::Discarded;
}

qint64 BrowserTab::frozenForMs() const
{
    if (m_frozenSinceMs <= 0) return 0;
    return QDateTime::currentMSecsSinceEpoch() - m_frozenSinceMs;
}

bool BrowserTab::canDiscard() const
{
    if (!m_page || !m_view || !m_window) return false;
    if (m_window->isTabVisibleInSplit(this) || m_window->isPopupFlowTab(this)) return false;
    if (m_loading || m_showingError || m_stopRequested) return false;
    if (m_page->recentlyAudible()) return false;
    const auto st = m_page->lifecycleState();
    return st == QWebEnginePage::LifecycleState::Active
           || st == QWebEnginePage::LifecycleState::Frozen;
}

void BrowserTab::discard()
{
    if (!canDiscard()) return;
    // QtWebEngine выгружает рендерер страницы, сохраняя вкладку, её адрес,
    // заголовок и историю; при возврате страница автоматически перезагрузится.
    stopOpenObservation(false,false);
    m_page->setLifecycleState(QWebEnginePage::LifecycleState::Discarded);
    if (m_page->lifecycleState() == QWebEnginePage::LifecycleState::Discarded) {
        m_openResponseUrl=QUrl();m_openResponseShared=false;m_openRendererObserver=false;
        m_loading = false;
        m_progress = 0;
        emit loadingChanged(false);
        emit progressChanged(0);
        // Heap glibc в основном процессе возвращаем ОС после выгрузки вкладок.
        QTimer::singleShot(1200, qApp, []() {
#if defined(__GLIBC__)
            malloc_trim(0);
#endif
        });
    }
}

void BrowserTab::activate()
{
    acknowledgeOpenUpdate();
    m_frozenSinceMs = 0;
    if (m_page) {
        const auto st = m_page->lifecycleState();
        if (st == QWebEnginePage::LifecycleState::Discarded) {
            // По документации Qt это автоматически перезагружает страницу.
            m_page->setLifecycleState(QWebEnginePage::LifecycleState::Active);
        } else if (st != QWebEnginePage::LifecycleState::Active) {
            m_page->setLifecycleState(QWebEnginePage::LifecycleState::Active);
        }
    }
    if(!m_openAllowed&&m_openRendererObserver)stopOpenObservation(true,true);
    applySiteOverrides();
    queueOpenUpdateSample();
}
