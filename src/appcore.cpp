#include "appcore.h"
#include "adblocker.h"
#include "browsercontext.h"
#include "browserwindow.h"
#include "browsertab.h"
#include "downloadmanager.h"
#include "filterupdater.h"
#include "i18n.h"
#include "firefoximport.h"
#include "fonts.h"
#include "settings.h"
#include "stores.h"
#include "theme.h"
#include "util.h"

#include <QApplication>
#include <QBuffer>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QIcon>
#include <QImage>
#include <QThread>
#include <QNetworkProxy>
#include <QPixmap>
#include <QSaveFile>
#include <QNetworkProxyFactory>
#include <QPalette>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>
#include <QWebEngineCookieStore>
#include <QWebEnginePage>
#include <QWebEngineProfile>

AppCore::AppCore(QObject* parent)
    : QObject(parent)
{
    QDir().mkpath(dt::configDir());
    QDir().mkpath(dt::dataDir());
    cleanupPendingOnStart();

    m_faviconCache.setMaxCost(8 * 1024 * 1024);

    m_settings = new Settings(this);
    I18n::setLanguage(m_settings->str(QStringLiteral("language")));
    // Восстановление/подготовка cookies Google: если пользователь ещё не вошёл в
    // аккаунт, старые остатки (в т.ч. __Host-GAPS, __Secure-ENID, _GRECAPTCHA)
    // удаляются, чтобы импорт из Firefox дал точный рабочий набор без капчи.
    if (!m_settings->flag(QStringLiteral("googleCaptchaCookiesRestored"))
        && !profileHasGoogleAuthCookies()) {
        if (clearGoogleProfileCookies()) {
            m_settings->setValue(QStringLiteral("googleEnidCleanupDone"), true);
        }
    }
    if (!m_settings->flag(QStringLiteral("googleEnidCleanupDone"))) {
        if (cleanupStaleGoogleEnidCookie()) {
            m_settings->setValue(QStringLiteral("googleEnidCleanupDone"), true);
        }
    }
    m_theme = new Theme(m_settings, this);
    m_history = new HistoryStore(this);
    m_bookmarks = new BookmarkStore(this);
    m_adBlocker = new AdBlocker(this);
    m_adBlocker->loadBuiltinSync();
    m_adBlocker->setTotalBlocked(static_cast<quint64>(qMax(0, m_settings->num(QStringLiteral("blockedTotal"), 0))));
    m_downloads = new DownloadManager(m_settings, this);
    m_filterUpdater = new FilterUpdater(m_adBlocker, m_settings, this);
    m_restoreUrls = m_settings->list(QStringLiteral("sessionUrls"));
    applyProxy();
    m_context = new BrowserContext(this, false, this);

    connect(m_settings, &Settings::changed, this, &AppCore::onSettingChanged);
    connect(m_settings, &Settings::bulkChanged, this, [this]() {
        m_theme->reload();
        m_needContextRefresh = true;
        m_needAdblockReload = true;
        scheduleRuntimeRefresh();
    });
    connect(m_theme, &Theme::changed, this, &AppCore::applyThemeToApp);
    applyThemeToApp();
}

AppCore::~AppCore()
{
    shutdown();
}

void AppCore::applyThemeToApp()
{
    if (!qApp) return;
    const ThemeColors& c = m_theme->colors();
    QPalette pal = qApp->palette();
    pal.setColor(QPalette::Window, c.bgBase);
    pal.setColor(QPalette::WindowText, c.text);
    pal.setColor(QPalette::Base, c.bgDeep);
    pal.setColor(QPalette::AlternateBase, c.bgBase);
    pal.setColor(QPalette::Text, c.text);
    pal.setColor(QPalette::Button, c.surfaceAlt);
    pal.setColor(QPalette::ButtonText, c.text);
    pal.setColor(QPalette::BrightText, Qt::white);
    pal.setColor(QPalette::Highlight, c.accent);
    pal.setColor(QPalette::HighlightedText, Qt::white);
    pal.setColor(QPalette::ToolTipBase, QColor(c.surfaceAlt.red(), c.surfaceAlt.green(), c.surfaceAlt.blue(), 255));
    pal.setColor(QPalette::ToolTipText, c.text);
    pal.setColor(QPalette::PlaceholderText, c.muted);
    pal.setColor(QPalette::Disabled, QPalette::Text, c.faint);
    pal.setColor(QPalette::Disabled, QPalette::ButtonText, c.faint);
    qApp->setPalette(pal);
    Fonts::ensureLoaded();
    const QString fontId = Fonts::normalizeId(m_settings ? m_settings->str(QStringLiteral("uiFont")) : QStringLiteral("inter"));
    QFont uiFont = Fonts::makeFont(fontId, 13);
    uiFont.setHintingPreference(QFont::PreferNoHinting);
    QApplication::setFont(uiFont);
    qApp->setStyleSheet(m_theme->qss());
}

void AppCore::cleanupPendingOnStart()
{
    const QString cfg = dt::configDir();
    const QFileInfo allMarker(cfg + QStringLiteral("/.clear_all_on_start"));
    const QFileInfo siteMarker(cfg + QStringLiteral("/.clear_site_data_on_start"));
    const bool clearAll = allMarker.exists();
    const bool clearSite = siteMarker.exists();
    if (clearAll) {
        QDir(dt::dataDir() + QStringLiteral("/profile")).removeRecursively();
        QDir(dt::dataDir() + QStringLiteral("/cache")).removeRecursively();
    } else if (clearSite) {
        QDir(dt::dataDir() + QStringLiteral("/profile")).removeRecursively();
    }
    if (clearAll) QFile::remove(allMarker.absoluteFilePath());
    if (clearSite) QFile::remove(siteMarker.absoluteFilePath());
}

bool AppCore::clearGoogleProfileCookies()
{
    const QString dbPath = dt::dataDir() + QStringLiteral("/profile/Cookies");
    if (!QFileInfo::exists(dbPath)) return true;
    const QString conn = QStringLiteral("dt_google_reset_cookies");
    bool ok = false;
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), conn);
        db.setDatabaseName(dbPath);
        db.setConnectOptions(QStringLiteral("QSQLITE_BUSY_TIMEOUT=2000"));
        if (db.open()) {
            QSqlQuery q(db);
            ok = q.exec(QStringLiteral(
                "DELETE FROM cookies WHERE "
                "host_key LIKE '%google.%' OR host_key LIKE '%youtube.%' OR host_key LIKE '%youtu.be' OR "
                "host_key LIKE '%gstatic.%' OR host_key LIKE '%ggpht.%' OR host_key LIKE '%ytimg.%' OR "
                "host_key LIKE '%googlevideo.%' OR host_key LIKE '%googleusercontent.%'"));
            db.close();
        }
    }
    QSqlDatabase::removeDatabase(conn);
    return ok;
}

bool AppCore::cleanupStaleGoogleEnidCookie()
{
    const QString dbPath = dt::dataDir() + QStringLiteral("/profile/Cookies");
    if (!QFileInfo::exists(dbPath)) return true;
    const QString conn = QStringLiteral("dt_google_enid_cleanup");
    bool ok = false;
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), conn);
        db.setDatabaseName(dbPath);
        db.setConnectOptions(QStringLiteral("QSQLITE_BUSY_TIMEOUT=2000"));
        if (db.open()) {
            QSqlQuery q(db);
            ok = q.exec(QStringLiteral(
                "DELETE FROM cookies WHERE name IN ('__Secure-ENID','ENID') AND ("
                "host_key LIKE '%google.%' OR host_key LIKE '%youtube.%' OR host_key LIKE '%gstatic.%')"));
            db.close();
        }
    }
    QSqlDatabase::removeDatabase(conn);
    return ok;
}

void AppCore::seedGoogleSearchNid()
{
    if (!m_context || !m_context->profile()) return;
    m_context->profile()->cookieStore()->setCookie(GoogleAuthFix::makeSearchNid(),
                                                   QUrl(QStringLiteral("https://www.google.com/")));
}

bool AppCore::profileHasGoogleAuthCookies() const
{
    const QString dbPath = dt::dataDir() + QStringLiteral("/profile/Cookies");
    if (!QFileInfo::exists(dbPath)) return false;
    const QString conn = QStringLiteral("dt_google_auth_check");
    bool has = false;
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), conn);
        db.setDatabaseName(dbPath);
        db.setConnectOptions(QStringLiteral("QSQLITE_BUSY_TIMEOUT=1500"));
        if (db.open()) {
            QSqlQuery q(db);
            if (q.exec(QStringLiteral(
                    "SELECT COUNT(*) FROM cookies WHERE ("
                    "host_key LIKE '%google.%' OR host_key LIKE '%youtube.%' OR "
                    "host_key LIKE '%gstatic.%' OR host_key LIKE '%googleusercontent.%'"
                    ") AND name IN ('SID','HSID','SSID','APISID','SAPISID','LSID',"
                    "'__Secure-1PSID','__Secure-3PSID','__Secure-1PAPISID','__Secure-3PAPISID',"
                    "'__Host-1PLSID','__Host-3PLSID','LOGIN_INFO')")) && q.next()) {
                has = q.value(0).toInt() > 0;
            }
            db.close();
        }
    }
    QSqlDatabase::removeDatabase(conn);
    return has;
}

void AppCore::applyFontSettingsLive()
{
    if (m_context) m_context->refreshFontScript();
    for (BrowserWindow* w : std::as_const(m_windows)) {
        if (!w) continue;
        BrowserContext* ctx = w->context();
        if (!ctx) continue;
        if (ctx != m_context) ctx->refreshFontScript();
        const QString js = ctx->fontUpdateScript();
        if (js.isEmpty()) continue;
        for (BrowserTab* tab : w->tabs()) {
            if (tab && tab->page()) tab->page()->runJavaScript(js);
        }
        w->updateFontPanel(js);
    }
}

void AppCore::applyLanguageSettingsLive()
{
    const QString lang = I18n::language();
    const QString js = QStringLiteral("window.DT && window.DT.applyLanguage && window.DT.applyLanguage('%1');").arg(lang);
    for (BrowserWindow* w : std::as_const(m_windows)) {
        if (!w) continue;
        for (BrowserTab* tab : w->tabs()) {
            if (!tab || !tab->page()) continue;
            const QUrl u = tab->page()->url();
            if (u.scheme() == QLatin1String("deeptiz")) {
                tab->page()->runJavaScript(js);
            }
        }
        w->onLanguageChanged();
    }
}

void AppCore::applyTypingSettingsLive()
{
    if (m_context) m_context->refreshTypingScript();
    for (BrowserWindow* w : std::as_const(m_windows)) {
        if (!w) continue;
        BrowserContext* ctx = w->context();
        if (!ctx) continue;
        if (ctx != m_context) ctx->refreshTypingScript();
        const QString js = ctx->typingUpdateScript();
        if (js.isEmpty()) continue;
        for (BrowserTab* tab : w->tabs()) {
            if (tab && tab->page()) tab->page()->runJavaScript(js);
        }
    }
}

bool AppCore::isPrivacyKey(const QString& key) const
{
    static const QSet<QString> keys = {
        QStringLiteral("adblock"), QStringLiteral("filterLists"),
        QStringLiteral("blockThirdPartyCookies"), QStringLiteral("blockThirdPartyRequests"),
        QStringLiteral("stripTrackingParams"), QStringLiteral("httpsOnly"),
        QStringLiteral("antiFingerprint"), QStringLiteral("disableWebRTC"),
        QStringLiteral("trimReferrer"), QStringLiteral("sendDNT"),
        QStringLiteral("denyPermissions"), QStringLiteral("blockPopups"),
        QStringLiteral("disableHyperlinkAudit"), QStringLiteral("dnsPrefetch"),
        QStringLiteral("customFilters"), QStringLiteral("customUserAgent")
    };
    return keys.contains(key);
}

void AppCore::onSettingChanged(const QString& key, const QVariant& value)
{
    Q_UNUSED(value);
    if (key == QLatin1String("theme") || key == QLatin1String("accent")
        || key == QLatin1String("panelOpacity") || key == QLatin1String("compactMode")
        || key == QLatin1String("animations") || key == QLatin1String("blurEnabled")
        || key == QLatin1String("typingAnimation") || key == QLatin1String("typingStyle")
        || key == QLatin1String("uiFont")) {
        m_theme->reload();
    }
    if (key.startsWith(QLatin1String("typing"))) {
        applyTypingSettingsLive();
    }
    if (key == QLatin1String("uiFont")) {
        applyFontSettingsLive();
    }
    if (key == QLatin1String("language")) {
        I18n::setLanguage(m_settings->str(QStringLiteral("language")));
        applyLanguageSettingsLive();
    }
    if (key == QLatin1String("safeBrowsing") && m_downloads) {
        m_downloads->rescanCompleted();
    }
    if (isPrivacyKey(key)) {
        m_needContextRefresh = true;
        scheduleRuntimeRefresh();
    }
    if (key == QLatin1String("adblock") || key == QLatin1String("filterLists")
        || key == QLatin1String("customFilters")) {
        m_needAdblockReload = true;
        scheduleRuntimeRefresh();
    }
    if (key == QLatin1String("proxyMode") || key == QLatin1String("proxyHost")
        || key == QLatin1String("proxyPort")) {
        applyProxy();
    }
}

void AppCore::scheduleRuntimeRefresh()
{
    if (m_runtimeRefreshQueued) return;
    m_runtimeRefreshQueued = true;
    QTimer::singleShot(0, this, [this]() {
        m_runtimeRefreshQueued = false;
        runRuntimeRefresh();
    });
}

void AppCore::runRuntimeRefresh()
{
    if (m_needContextRefresh) {
        m_needContextRefresh = false;
        if (m_context) m_context->refreshFromSettings();
    }
    if (m_needAdblockReload) {
        m_needAdblockReload = false;
        if (m_settings->flag(QStringLiteral("adblock"))) {
            m_adBlocker->reloadAsync(m_settings->str(QStringLiteral("customFilters")),
                                     m_settings->flag(QStringLiteral("filterLists")));
        } else {
            m_adBlocker->reloadAsync(QString(), false);
        }
    }
}

void AppCore::applyProxy()
{
    const QString mode = m_settings->str(QStringLiteral("proxyMode"));
    const QString host = m_settings->str(QStringLiteral("proxyHost")).trimmed();
    const int port = m_settings->num(QStringLiteral("proxyPort"), 9050);
    if (mode == QLatin1String("none")) {
        QNetworkProxyFactory::setUseSystemConfiguration(false);
        QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::NoProxy));
    } else if (mode == QLatin1String("system")) {
        QNetworkProxyFactory::setUseSystemConfiguration(true);
    } else if (mode == QLatin1String("http")) {
        QNetworkProxyFactory::setUseSystemConfiguration(false);
        QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::HttpProxy, host, static_cast<quint16>(port)));
    } else if (mode == QLatin1String("socks5")) {
        QNetworkProxyFactory::setUseSystemConfiguration(false);
        QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::Socks5Proxy,
                                                         host.isEmpty() ? QStringLiteral("127.0.0.1") : host,
                                                         static_cast<quint16>(port > 0 ? port : 9050)));
    }
}

void AppCore::start(const QStringList& args)
{
    if (m_started) return;
    m_started = true;

    // Загружаем существующие cookies в известный список до открытия окон,
    // чтобы работала точечная чистка при CookieMismatch/капче.
    if (m_context) {
        m_context->loadKnownCookies();
        QElapsedTimer waiter;
        waiter.start();
        int lastCount = -1;
        int stable = 0;
        while (waiter.elapsed() < 450 && stable < 8) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 15);
            QThread::msleep(5);
            const int n = m_context->knownCookieCount();
            if (n == lastCount) ++stable;
            else { lastCount = n; stable = 0; }
        }
    }

    // Однократный перенос cookies Google/Яндекса из Firefox: свежий профиль
    // иначе получает капчу с этого IP. При входе в Google конфликтующие
    // авторизационные cookies автоматически снимаются в BrowserTab.
    const bool alreadyRestored = m_settings->flag(QStringLiteral("googleCaptchaCookiesRestored"));
    bool importedFull = false;
    if (!m_settings->flag(QStringLiteral("firefoxCookieImportDone"))) {
        const int n = importFirefoxSearchCookies();
        if (n > 0) importedFull = true;
    }
    // Восстановление после исправления CookieMismatch: возвращаем полный набор
    // cookies Firefox (без __Secure-ENID), а NID поиска ставим проверенный,
    // иначе Google в связке с QtWebEngine показывает /sorry/index (капчу).
    if (!alreadyRestored) {
        if (!importedFull && !profileHasGoogleAuthCookies()) {
            const int n = importFirefoxSearchCookies();
            if (n > 0) importedFull = true;
        }
        seedGoogleSearchNid();
        QThread::msleep(350);
        m_settings->setValue(QStringLiteral("googleCaptchaCookiesRestored"), true);
        if (importedFull) m_settings->setValue(QStringLiteral("firefoxCookieImportDone"), true);
    } else if (importedFull) {
        QThread::msleep(300);
        m_settings->setValue(QStringLiteral("firefoxCookieImportDone"), true);
    }

    QStringList urls;
    bool privateFlag = false;
    for (int i = 0; i < args.size(); ++i) {
        const QString a = args.at(i);
        if (a == QLatin1String("--private")) { privateFlag = true; continue; }
        if (a == QLatin1String("--url")) {
            if (i + 1 < args.size()) urls << args.at(++i);
            continue;
        }
        if (a.startsWith(QLatin1String("--url="))) { urls << a.mid(6); continue; }
        if (a.startsWith(QLatin1Char('-'))) continue;
        urls << a;
    }

    if (m_settings->flag(QStringLiteral("adblock"))) {
        m_adBlocker->reloadAsync(m_settings->str(QStringLiteral("customFilters")),
                                 m_settings->flag(QStringLiteral("filterLists")));
    }
    QTimer::singleShot(1500, this, [this]() { m_filterUpdater->maybeAutoUpdate(); });

    QStringList initial;
    if (!urls.isEmpty()) {
        for (const QString& u : urls) initial << urlFromInput(u).toString();
        if (BrowserWindow* w = openWindow(initial, privateFlag)) w->showSplash();
        return;
    }

    const QString mode = m_settings->str(QStringLiteral("startupMode"));
    // Первый запуск: спокойное знакомство с браузером в отдельной вкладке.
    // Его можно пропустить кнопкой справа внизу; после «Готово»/«Пропустить»
    // открывается новая вкладка и onboardingDone сохраняется.
    const bool languageChosenBefore = Settings::peek().contains(QStringLiteral("language"));
    if (!privateFlag && (!m_settings->flag(QStringLiteral("onboardingDone")) || !languageChosenBefore)) {
        QStringList first{QStringLiteral("deeptiz://welcome")};
        if (mode == QLatin1String("restore") && !m_restoreUrls.isEmpty()) {
            first += m_restoreUrls;
        } else if (mode == QLatin1String("homepage") && !m_settings->str(QStringLiteral("homepage")).trimmed().isEmpty()) {
            first << urlFromInput(m_settings->str(QStringLiteral("homepage"))).toString();
        }
        if (BrowserWindow* w = openWindow(first, false)) w->showSplash();
        return;
    }
    BrowserWindow* win = nullptr;
    if (mode == QLatin1String("restore") && !m_restoreUrls.isEmpty()) {
        win = openWindow(m_restoreUrls, false);
    } else if (mode == QLatin1String("homepage") && !m_settings->str(QStringLiteral("homepage")).trimmed().isEmpty()) {
        win = openWindow({ urlFromInput(m_settings->str(QStringLiteral("homepage"))).toString() }, false);
    } else {
        win = openWindow({ QStringLiteral("deeptiz://newtab") }, false);
    }
    if (win) win->showSplash();
}

void AppCore::shutdown()
{
    if (!m_settings) return;
    static bool done = false;
    if (done) return;
    done = true;

    if (m_settings->flag(QStringLiteral("clearOnExit"))) {
        QFile marker(dt::configDir() + QStringLiteral("/.clear_all_on_start"));
        if (marker.open(QIODevice::WriteOnly)) {
            marker.write("1");
            marker.close();
        }
        if (m_context) {
            m_context->profile()->cookieStore()->deleteAllCookies();
            m_context->profile()->clearHttpCache();
        }
        if (m_history) m_history->clear();
    }
    if (m_settings->flag(QStringLiteral("clearOnExit")) || m_restoreUrls != m_settings->list(QStringLiteral("sessionUrls"))) {
        QVariantList l;
        for (const QString& u : m_restoreUrls) l << u;
        m_settings->setValue(QStringLiteral("sessionUrls"), l);
    }
    m_settings->setValue(QStringLiteral("blockedTotal"),
                         static_cast<int>(qMin<quint64>(m_adBlocker->totalBlocked(), 2000000000ULL)));
    if (m_history) m_history->save();
    if (m_bookmarks) m_bookmarks->save();
    m_settings->saveNow();
}

QString AppCore::searchUrl(const QString& query) const
{
    const QString q = QString::fromLatin1(QUrl::toPercentEncoding(query));
    const QString engine = m_settings->str(QStringLiteral("searchEngine"));
    if (engine == QLatin1String("yandex")) return QStringLiteral("https://yandex.ru/search/?text=%1").arg(q);
    return QStringLiteral("https://www.google.com/search?q=%1").arg(q);
}

QUrl AppCore::urlFromInput(const QString& inputRaw) const
{
    const QString input = inputRaw.trimmed();
    if (input.isEmpty()) return QUrl(QStringLiteral("deeptiz://newtab"));

    static const QRegularExpression localRe(QStringLiteral("^localhost(?::\\d{1,5})?(?:[/?#].*)?$"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression ipRe(QStringLiteral("^(?:\\d{1,3}\\.){3}\\d{1,3}(?::\\d{1,5})?(?:[/?#].*)?$"));
    static const QRegularExpression domainRe(QStringLiteral("^(?:[\\p{L}\\p{N}](?:[\\p{L}\\p{N}-]*[\\p{L}\\p{N}])?\\.)+[\\p{L}]{2,}(?::\\d{1,5})?(?:[/?#].*)?$"));
    static const QRegularExpression schemeRe(QStringLiteral("^([a-zA-Z][a-zA-Z0-9+.-]*):"));

    const QRegularExpressionMatch sm = schemeRe.match(input);
    const QString scheme = sm.hasMatch() ? sm.captured(1).toLower() : QString();
    // Готовый URL (в том числе из поисковой строки, сессии или адресной строки)
    // не должен повторно превращаться в поисковый запрос из-за пробелов в query.
    if (scheme == QLatin1String("http") || scheme == QLatin1String("https")
        || scheme == QLatin1String("deeptiz") || scheme == QLatin1String("file")
        || scheme == QLatin1String("about")) {
        return QUrl(input);
    }
    if (input.contains(QLatin1Char(' ')) || input.contains(QLatin1Char('\t'))) {
        return QUrl(searchUrl(input));
    }
    if (sm.hasMatch() && scheme != QLatin1String("localhost") && !scheme.contains(QLatin1Char('.'))) {
        return QUrl(searchUrl(input));
    }
    if (localRe.match(input).hasMatch() || ipRe.match(input).hasMatch()) {
        return QUrl(QStringLiteral("http://") + input);
    }
    if (domainRe.match(input).hasMatch()) {
        return QUrl(QStringLiteral("https://") + input);
    }
    return QUrl(searchUrl(input));
}

QString AppCore::downloadsDir() const
{
    QString dir = m_settings->str(QStringLiteral("downloadDir")).trimmed();
    if (dir.isEmpty()) {
        dir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
        if (dir.isEmpty()) dir = QDir::homePath() + QStringLiteral("/Downloads");
    }
    return dir;
}

BrowserWindow* AppCore::openWindow(const QStringList& urls, bool privateMode)
{
    auto* w = new BrowserWindow(this, privateMode);
    w->setAttribute(Qt::WA_DeleteOnClose, true);
    m_windows.append(w);
    connect(w, &QObject::destroyed, this, [this, w]() {
        m_windows.removeAll(w);
        if (m_windows.isEmpty() && !m_restarting) {
            QTimer::singleShot(0, qApp, &QCoreApplication::quit);
        }
    });
    w->show();
    w->openInitial(urls);
    return w;
}

void AppCore::captureSession(BrowserWindow* window)
{
    if (!window || window->isPrivate()) return;
    const QStringList urls = window->sessionUrls();
    if (urls == m_restoreUrls) return;
    m_restoreUrls = urls;
    QVariantList l;
    for (const QString& u : urls) l << u;
    m_settings->setValue(QStringLiteral("sessionUrls"), l);
}

void AppCore::restartBrowser()
{
    m_restarting = true;
    m_settings->saveNow();
    m_history->save();
    m_bookmarks->save();
    const QString exe = QCoreApplication::applicationFilePath();
    QStringList args = QCoreApplication::arguments();
    if (!args.isEmpty()) args.removeFirst();
    QProcess::startDetached(exe, args);
    QCoreApplication::quit();
}

bool AppCore::isAdblockException(const QString& host) const
{
    return m_adblockExceptions.contains(host.toLower());
}

void AppCore::setAdblockException(const QString& host, bool except)
{
    const QString h = host.toLower();
    if (h.isEmpty()) return;
    if (except) m_adblockExceptions.insert(h);
    else m_adblockExceptions.remove(h);
}

bool AppCore::isJsDisabled(const QString& host) const
{
    return m_jsDisabledHosts.contains(host.toLower());
}

void AppCore::setJsDisabled(const QString& host, bool disabled)
{
    const QString h = host.toLower();
    if (h.isEmpty()) return;
    if (disabled) m_jsDisabledHosts.insert(h);
    else m_jsDisabledHosts.remove(h);
}

void AppCore::clearBrowsingData(const QString& scope)
{
    const bool all = scope == QLatin1String("all");
    if (all || scope == QLatin1String("cache")) {
        if (m_context) m_context->profile()->clearHttpCache();
    }
    if (all || scope == QLatin1String("cookies") || scope == QLatin1String("storage")) {
        if (m_context) m_context->profile()->cookieStore()->deleteAllCookies();
        for (BrowserWindow* w : std::as_const(m_windows)) {
            if (w->context() && w->context() != m_context) {
                w->context()->profile()->cookieStore()->deleteAllCookies();
            }
        }
    }
    if (all || scope == QLatin1String("history")) {
        m_history->clear();
    }
    if (all) {
        QFile marker(dt::configDir() + QStringLiteral("/.clear_all_on_start"));
        if (marker.open(QIODevice::WriteOnly)) { marker.write("1"); marker.close(); }
    } else if (scope == QLatin1String("storage")) {
        QFile marker(dt::configDir() + QStringLiteral("/.clear_site_data_on_start"));
        if (marker.open(QIODevice::WriteOnly)) { marker.write("1"); marker.close(); }
    }
}

int AppCore::importFirefoxSearchCookies()
{
    if (!m_context || !m_context->profile()) return 0;
    const FirefoxImport::Result r = FirefoxImport::importSearchCookies(m_context->profile());
    return r.imported;
}

QString AppCore::faviconHost(const QString& pageUrl) const
{
    const QUrl u(pageUrl);
    const QString scheme = u.scheme().toLower();
    if (!u.isValid() || (scheme != QLatin1String("http") && scheme != QLatin1String("https"))) return {};
    return u.host().toLower();
}

QString AppCore::faviconPath(const QString& host) const
{
    QString safe = host.toLower();
    safe.replace(QRegularExpression(QStringLiteral("[^a-z0-9._-]")), QStringLiteral("_"));
    if (safe.isEmpty()) safe = QStringLiteral("unknown");
    return dt::configDir() + QStringLiteral("/favicons/") + safe + QStringLiteral(".png");
}

QByteArray AppCore::faviconPng(const QString& host) const
{
    if (const QByteArray* cached = m_faviconCache.object(host)) return *cached;
    QFile f(faviconPath(host));
    QByteArray data;
    if (f.open(QIODevice::ReadOnly)) data = f.readAll();
    if (!data.isEmpty()) {
        m_faviconCache.insert(host, new QByteArray(data), qMax(1, data.size()));
    }
    return data;
}

void AppCore::saveFavicon(const QUrl& pageUrl, const QIcon& icon)
{
    if (icon.isNull()) return;
    const QString host = faviconHost(pageUrl.toString());
    if (host.isEmpty()) return;
    const QPixmap pm = icon.pixmap(QSize(64, 64));
    if (pm.isNull()) return;
    QByteArray png;
    QBuffer buf(&png);
    if (!buf.open(QIODevice::WriteOnly)) return;
    if (!pm.save(&buf, "PNG")) return;
    buf.close();
    const QByteArray old = faviconPng(host);
    if (old == png) return;
    m_faviconCache.insert(host, new QByteArray(png), qMax(1, png.size()));
    QDir().mkpath(dt::configDir() + QStringLiteral("/favicons"));
    QSaveFile f(faviconPath(host));
    if (f.open(QIODevice::WriteOnly)) {
        f.write(png);
        f.commit();
    }
    emit faviconChanged(host);
}

QString AppCore::faviconDataUrl(const QString& pageUrl) const
{
    const QString host = faviconHost(pageUrl);
    if (host.isEmpty()) return {};
    const QByteArray png = faviconPng(host);
    if (png.isEmpty()) return {};
    return QStringLiteral("data:image/png;base64,") + QString::fromLatin1(png.toBase64());
}

QIcon AppCore::faviconForUrl(const QString& pageUrl) const
{
    const QString host = faviconHost(pageUrl);
    if (host.isEmpty()) return {};
    const QByteArray png = faviconPng(host);
    if (png.isEmpty()) return {};
    QPixmap pm;
    if (!pm.loadFromData(png, "PNG")) return {};
    return QIcon(pm);
}

QVariantMap AppCore::buildUiState()
{
    QVariantMap ui;
    ui[QStringLiteral("theme")] = m_theme->toMap();
    ui[QStringLiteral("version")] = QCoreApplication::applicationVersion();
    ui[QStringLiteral("blockedSession")] = static_cast<qlonglong>(m_adBlocker->sessionBlocked());
    ui[QStringLiteral("blockedTotal")] = static_cast<qlonglong>(m_adBlocker->totalBlocked());
    ui[QStringLiteral("ruleCount")] = m_adBlocker->ruleCount();
    ui[QStringLiteral("filterStatus")] = m_filterUpdater->statusText();
    ui[QStringLiteral("filterUpdating")] = m_filterUpdater->isBusy();
    ui[QStringLiteral("adblockReloading")] = m_adBlocker->isReloading();
    ui[QStringLiteral("engine")] = QStringLiteral("QtWebEngine (Chromium) · Qt %1").arg(QString::fromLatin1(qVersion()));
    QVariantMap paths;
    paths[QStringLiteral("config")] = dt::configDir();
    paths[QStringLiteral("data")] = dt::dataDir();
    paths[QStringLiteral("downloads")] = downloadsDir();
    paths[QStringLiteral("filters")] = dt::filtersDir();
    ui[QStringLiteral("paths")] = paths;
    ui[QStringLiteral("historyCount")] = m_history->count();
    ui[QStringLiteral("bookmarkCount")] = m_bookmarks->count();
    ui[QStringLiteral("downloadsDir")] = downloadsDir();
    return ui;
}
