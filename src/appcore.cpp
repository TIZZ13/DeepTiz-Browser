#include <QDesktopServices>
#include "appcore.h"
#include "bookmarkupdates.h"
#include "passwordvault.h"
#include "adblocker.h"
#include "browsercontext.h"
#include "browserwindow.h"
#include "browsertab.h"
#include "downloadmanager.h"
#include "filterupdater.h"
#include "i18n.h"
#include "firefoximport.h"
#include "fonts.h"
#include "extensionmanager.h"
#include "extensionruntime.h"
#include "localproxy.h"
#include "updatemanager.h"
#include "settings.h"
#include "stores.h"
#include "theme.h"
#include "util.h"

#include <QApplication>
#include <QUuid>
#include <algorithm>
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
#include <QPointer>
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
#include <QWebEngineScript>
#include <QWebEngineProfile>

AppCore::AppCore(QObject* parent)
    : QObject(parent)
{
    QDir().mkpath(dt::configDir());
    QDir().mkpath(dt::dataDir());
#if !defined(Q_OS_WIN)
    QDir().mkpath(dt::dataDir() + QStringLiteral("/profile"));
    QDir().mkpath(dt::dataDir() + QStringLiteral("/extensions"));
    const auto restrictDir = [](const QString& path) {
        QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    };
    restrictDir(dt::configDir());
    restrictDir(dt::dataDir());
    restrictDir(dt::dataDir() + QStringLiteral("/profile"));
    restrictDir(dt::dataDir() + QStringLiteral("/extensions"));
#endif
    cleanupPendingOnStart();

    const qint64 totalRamMb = dt::totalMemoryMb();
    m_faviconCache.setMaxCost(totalRamMb > 0 && totalRamMb <= 4096 ? 4 * 1024 * 1024 : 8 * 1024 * 1024);

    m_settings = new Settings(this);
    I18n::setLanguage(m_settings->str(QStringLiteral("language")));
    m_theme = new Theme(m_settings, this);
    m_passwords = new dt::PasswordVault(m_settings, m_theme, this);
    m_history = new HistoryStore(this);
    m_searchHistory = new SearchHistoryStore(this);
    m_bookmarks = new BookmarkStore(this);
    m_bookmarkUpdates = new dt::BookmarkUpdates(dt::configDir()+QStringLiteral("/bookmark-updates.json"),this);
    connect(m_bookmarkUpdates,&dt::BookmarkUpdates::changed,this,&AppCore::startUpdatesChanged);
    m_bookmarkUpdates->setEnabled(m_settings->flag(QStringLiteral("bookmarkUpdates")));
    syncBookmarkCandidates();
    connect(m_bookmarks,&BookmarkStore::changed,this,&AppCore::syncBookmarkCandidates);
    m_adBlocker = new AdBlocker(this);
    m_adBlocker->loadBuiltinSync();
    m_adBlocker->setTotalBlocked(static_cast<quint64>(qMax(0, m_settings->num(QStringLiteral("blockedTotal"), 0))));
    m_downloads = new DownloadManager(m_settings, this);
    m_filterUpdater = new FilterUpdater(m_adBlocker, m_settings, this);
    m_restoreUrls = m_settings->list(QStringLiteral("sessionUrls"));
    if (LocalProxy::reservedPort() != 0) LocalProxy::instance().start();
    applyProxy();
    // Extension state and the Chromium profile are intentionally loaded later,
    // after the window is on screen. They are the heaviest part of a cold start.
    m_extensions = new ExtensionManager(this);
    m_runtime = new ExtensionRuntime(this, this);
    m_updates = new UpdateManager(this);

    connect(m_settings, &Settings::changed, this, &AppCore::onSettingChanged);
    connect(m_settings, &Settings::bulkChanged, this, [this]() {
        m_bookmarkUpdates->setEnabled(m_settings->flag(QStringLiteral("bookmarkUpdates"))); syncBookmarkCandidates(); updateBookmarkSession();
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

void AppCore::syncBookmarkCandidates()
{
    if (!m_settings->flag(QStringLiteral("bookmarkUpdates"))) { m_bookmarkUpdates->setBookmarks({}); return; }
    QSet<QString> keys;
    for(const auto& b:m_bookmarks->all()){
        if(b.type!=BookmarkStore::TypeBookmark)continue;
        const QString key=dt::BookmarkUpdates::bookmarkKey(QUrl(b.url));
        if(!key.isEmpty())keys.insert(key);
    }
    m_bookmarkUpdates->setBookmarks(keys);
    for(auto*w:std::as_const(m_windows))if(w&&!w->isPrivate())inspectBookmarkedPage(w->currentTab(),false);
}

void AppCore::updateBookmarkSession()
{
    bool normal=false,priv=false;for(auto*w:std::as_const(m_windows))if(w){if(w->isPrivate())priv=true;else normal=true;}
    m_bookmarkUpdates->setSessionAllowed(normal&&!priv);
    const bool allow=normal&&!priv&&m_settings->flag(QStringLiteral("bookmarkUpdates"));
    if(m_openUpdatesAllowed==allow)return;
    m_openUpdatesAllowed=allow;
    for(auto*w:std::as_const(m_windows))if(w)for(auto*t:w->tabs())if(t)t->setOpenUpdatesAllowed(allow&&!w->isPrivate());
    if(!allow)m_openNotices.clear();
    emit startUpdatesChanged();
}

void AppCore::registerOpenUpdates(BrowserTab*tab){
    if(!tab)return;
    connect(tab,&BrowserTab::openUpdateChanged,this,[this,tab](){
        if(!m_openUpdatesAllowed||tab->isPrivate()||tab->openUpdate().isEmpty())m_openNotices.remove(tab);
        else m_openNotices[tab]={QUuid::createUuid().toString(QUuid::WithoutBraces),++m_updateOrder};
        emit startUpdatesChanged();
    });
    connect(tab,&QObject::destroyed,this,[this,tab](){if(m_openNotices.remove(tab))emit startUpdatesChanged();});
    tab->setOpenUpdatesAllowed(m_openUpdatesAllowed&&!tab->isPrivate());
}
QVariantList AppCore::startUpdates(BrowserWindow*owner)const{
    QVariantList out;if(!m_openUpdatesAllowed||!owner||owner->isPrivate()||!m_windows.contains(owner))return out;
    QSet<QString> providers;
    auto tabs=m_openNotices.keys();
    std::sort(tabs.begin(),tabs.end(),[this](BrowserTab*a,BrowserTab*b){return m_openNotices.value(a).order>m_openNotices.value(b).order;});
    for(auto*t:tabs){
        if(!t||t->isPrivate())continue;auto row=t->openUpdate();if(row.isEmpty()||row.value("detail").toString().isEmpty())continue;
        auto w=t->browserWindow();if(!w||!m_windows.contains(w)||!w->tabs().contains(t))continue;
        row.insert("id",m_openNotices.value(t).id);
        out<<QVariantMap{{"id",row["id"]},{"kind",row["kind"]},{"source",row["source"]},{"detail",row["detail"]}};
        const auto key=dt::BookmarkUpdates::keyFor(t->url());if(!key.isEmpty())providers.insert(key);
        if(out.size()>=12)return out;
    }
    for(const auto&v:m_bookmarkUpdates->publicUpdates()){
        auto row=v.toMap();if(providers.contains(row.value("key").toString()))continue;
        // Never expose arbitrary URLs/commands or local fingerprints to the start page.
        row.remove("url");row.remove("key");out<<row;if(out.size()>=12)break;
    }return out;
}
bool AppCore::useStartUpdate(BrowserWindow*owner,const QString&id,bool open){
    if(!m_openUpdatesAllowed||!owner||owner->isPrivate()||!m_windows.contains(owner)||id.size()>90)return false;
    auto select=[owner](BrowserTab*t){auto*w=t->browserWindow();w->setCurrentTab(t);
        if(w!=owner){if(w->isMinimized())w->showNormal();w->raise();w->activateWindow();}
    };
    for(auto*t:m_openNotices.keys()){
        if(!t||t->isPrivate()||m_openNotices.value(t).id!=id||t->openUpdate().isEmpty())continue;
        auto*w=t->browserWindow();if(!w||!m_windows.contains(w)||!w->tabs().contains(t))return false;
        t->acknowledgeOpenUpdate();if(open)select(t);return true;
    }
    for(const auto&v:m_bookmarkUpdates->publicUpdates()){
        const auto row=v.toMap();if(row.value("id").toString()!=id)continue;
        const auto key=row.value("key").toString();const QUrl dest(row.value("url").toString());
        if(key.isEmpty()||dt::BookmarkUpdates::keyFor(dest)!=key)return false;
        m_bookmarkUpdates->markRead(dest);
        if(open){
            for(auto*w:std::as_const(m_windows))if(w&&!w->isPrivate())for(auto*t:w->tabs())
                if(t&&dt::BookmarkUpdates::keyFor(t->url())==key){select(t);return true;}
            owner->addTab(dest,true);
        }
        return true;
    }return false;
}
void AppCore::inspectBookmarkedPage(BrowserTab*tab,bool markRead)
{
    if(!tab||tab->isPrivate()||!tab->page()||tab->isLoading())return;
    const QUrl u=tab->page()->url();if(!m_bookmarkUpdates->mayObserve(u))return;
    // Confirm using metadata from the actual normal main-frame document, not a URL guess.
    // The result is a boolean, never page text or session information.
    if(dt::BookmarkUpdates::keyFor(u).isEmpty()){
        if(!tab->claimLocalComparison(u))return;
        static const QString sample=[](){QFile f(":/scripts/bookmark-snapshot.js");return f.open(QIODevice::ReadOnly)?QString::fromUtf8(f.readAll()):QString{};}();
        if(sample.isEmpty())return;
        const auto doc=tab->localDocumentId(), gen=m_bookmarkUpdates->generation();
        QPointer<BrowserTab> guard(tab);QPointer<dt::BookmarkUpdates> service=m_bookmarkUpdates;
        QString script=sample;script.replace(QStringLiteral("__DT_SHARED_PUBLIC__"),tab->sharedPublicResponse()?QStringLiteral("true"):QStringLiteral("false"));
        tab->page()->runJavaScript(script,QWebEngineScript::ApplicationWorld,[guard,service,u,markRead,doc,gen](const QVariant&v){
            if(!guard||!service||service->generation()!=gen||guard->localDocumentId()!=doc||!guard->page()||guard->page()->url()!=u||guard->isPrivate()||!v.isValid())return;
            service->compareLocal(u,v.toString(),markRead);
        });return;
    }
    const bool git=u.host()==QLatin1String("github.com");
    const auto key=dt::BookmarkUpdates::keyFor(u);
    const QString script=git ? QStringLiteral("(()=>{const m=n=>document.querySelector('meta[name=\"'+n+'\"]')?.content||'';return m('octolytics-dimension-repository_public')==='true' && m('octolytics-dimension-repository_nwo').toLowerCase()===%1;})()")
        .arg("'"+key.mid(3)+"'") : QStringLiteral("(()=>{const a=document.querySelector('meta[property=\"og:url\"]')?.content || document.querySelector('link[rel=canonical]')?.href; if(!a)return false;try{const u=new URL(a);return u.origin==='https://store.steampowered.com'&&u.pathname.split('/')[1]==='app'&&u.pathname.split('/')[2]==='%1';}catch{return false;}})()").arg(key.mid(6));
    QPointer<BrowserTab> guard(tab);QPointer<dt::BookmarkUpdates> service=m_bookmarkUpdates;
    tab->page()->runJavaScript(script,QWebEngineScript::ApplicationWorld,[guard,service,u,markRead](const QVariant&v){
        if(!guard||!service||!guard->page()||guard->page()->url()!=u||guard->isPrivate()||!v.isValid())return;
        service->observe(u,v.toBool(),markRead);
    });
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
        w->updateTypingPanel(js);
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
    if (key == QLatin1String("bookmarkUpdates")) {m_bookmarkUpdates->setEnabled(value.toBool()); syncBookmarkCandidates(); updateBookmarkSession();}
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
    const quint16 localPort = LocalProxy::reservedPort();
    if (mode == QLatin1String("none") && localPort != 0) {
        QNetworkProxyFactory::setUseSystemConfiguration(false);
        // Qt WebEngine picks up the application proxy for its network stack.
        // Route through our local proxy so extensions can switch DIRECT/VPN
        // dynamically without restarting Chromium.
        QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::HttpProxy,
                                                         QStringLiteral("127.0.0.1"), localPort));
        LocalProxy::instance().setManualProxy(QStringLiteral("none"), QString(), 0);
    } else if (mode == QLatin1String("none")) {
        QNetworkProxyFactory::setUseSystemConfiguration(false);
        QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::NoProxy));
        LocalProxy::instance().setManualProxy(QStringLiteral("none"), QString(), 0);
    } else if (mode == QLatin1String("system")) {
        QNetworkProxyFactory::setUseSystemConfiguration(true);
        LocalProxy::instance().setManualProxy(QStringLiteral("none"), QString(), 0);
    } else if (mode == QLatin1String("http") && localPort != 0) {
        QNetworkProxyFactory::setUseSystemConfiguration(false);
        QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::HttpProxy,
                                                         QStringLiteral("127.0.0.1"), localPort));
        LocalProxy::instance().setManualProxy(QStringLiteral("http"), host, port);
    } else if (mode == QLatin1String("http")) {
        QNetworkProxyFactory::setUseSystemConfiguration(false);
        QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::HttpProxy, host, static_cast<quint16>(port)));
        LocalProxy::instance().setManualProxy(QStringLiteral("none"), QString(), 0);
    } else if (mode == QLatin1String("socks5")) {
        LocalProxy::instance().setManualProxy(QStringLiteral("none"), QString(), 0);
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
    if (m_updates) m_updates->start();

    // Cookies NEVER ship with the browser and are never shared between users.
    // A fresh profile starts completely clean; Google/Yandex issue their own
    // cookies on first visit. Importing Firefox cookies is strictly manual
    // (Settings -> Privacy) so stale Firefox auth cookies cannot break Google
    // or YouTube sign-in on a fresh profile.

    QStringList urls;
    QStringList extensionPaths;
    bool privateFlag = false;
    for (int i = 0; i < args.size(); ++i) {
        const QString a = args.at(i);
        if (a == QLatin1String("--private")) { privateFlag = true; continue; }
        if (a == QLatin1String("--url")) {
            if (i + 1 < args.size()) urls << args.at(++i);
            continue;
        }
        if (a.startsWith(QLatin1String("--url="))) { urls << a.mid(6); continue; }
        if (a == QLatin1String("--install-extension")) {
            if (i + 1 < args.size()) extensionPaths << args.at(++i);
            continue;
        }
        if (a.startsWith(QLatin1String("--install-extension="))) {
            extensionPaths << a.mid(20);
            continue;
        }
        if (a.startsWith(QLatin1Char('-'))) continue;
        urls << a;
    }
    for (const QString& path : extensionPaths) {
        if (m_extensions) m_extensions->installFromFile(path);
    }

    QStringList initial;
    if (!urls.isEmpty()) {
        for (const QString& raw : urls) {
            const QString trimmed = raw.trimmed();
            if (trimmed.isEmpty()) continue;
            const QUrl parsed(trimmed);
            const QString scheme = parsed.scheme().toLower();
            // Custom/OAuth callback schemes go to the OS protocol handler, just
            // like arguments forwarded to an already running instance.
            if (parsed.isValid() && !scheme.isEmpty()
                && scheme != QLatin1String("http") && scheme != QLatin1String("https")
                && scheme != QLatin1String("deeptiz") && scheme != QLatin1String("file")
                && scheme != QLatin1String("about") && scheme != QLatin1String("view-source")) {
                QDesktopServices::openUrl(parsed);
                continue;
            }
            initial << urlFromInput(trimmed).toString();
        }
    } else {
        const QString mode = m_settings->str(QStringLiteral("startupMode"));
        // Первый запуск: спокойное знакомство с браузером в отдельной вкладке.
        // Его можно пропустить кнопкой справа внизу; после «Готово»/«Пропустить»
        // открывается новая вкладка и onboardingDone сохраняется.
        const bool languageChosenBefore = Settings::peek().contains(QStringLiteral("language"));
        if (!privateFlag && (!m_settings->flag(QStringLiteral("onboardingDone")) || !languageChosenBefore)) {
            initial << QStringLiteral("deeptiz://welcome");
            if (mode == QLatin1String("restore") && !m_restoreUrls.isEmpty()) {
                initial += m_restoreUrls;
            } else if (mode == QLatin1String("homepage") && !m_settings->str(QStringLiteral("homepage")).trimmed().isEmpty()) {
                initial << urlFromInput(m_settings->str(QStringLiteral("homepage"))).toString();
            }
        } else if (!privateFlag && !m_settings->flag(QStringLiteral("setupDone"))) {
            // После приветствия один раз предлагаем быстро настроить браузер.
            initial << QStringLiteral("deeptiz://setup");
            if (mode == QLatin1String("restore") && !m_restoreUrls.isEmpty()) {
                initial += m_restoreUrls;
            } else if (mode == QLatin1String("homepage") && !m_settings->str(QStringLiteral("homepage")).trimmed().isEmpty()) {
                initial << urlFromInput(m_settings->str(QStringLiteral("homepage"))).toString();
            }
        } else if (mode == QLatin1String("restore") && !m_restoreUrls.isEmpty()) {
            initial = m_restoreUrls;
        } else if (mode == QLatin1String("homepage") && !m_settings->str(QStringLiteral("homepage")).trimmed().isEmpty()) {
            initial << urlFromInput(m_settings->str(QStringLiteral("homepage"))).toString();
        } else {
            initial << QStringLiteral("deeptiz://newtab");
        }
    }

    bool networkStartup = false;
    for (const QString& u : initial) {
        const QString scheme = QUrl(u).scheme().toLower();
        if (scheme == QLatin1String("http") || scheme == QLatin1String("https")
            || scheme == QLatin1String("ftp")) {
            networkStartup = true;
            break;
        }
    }

    // Keep the v1.2.0 startup order around the splash: finish the heavy engine
    // and profile preparation before the window/splash are shown, so the splash
    // animation never freezes or skips while Chromium initializes.
    if (networkStartup && m_extensions) m_extensions->ensureLoaded();
    if (!privateFlag) ensurePersistentContext();

    BrowserWindow* win = openWindow(initial, privateFlag);
    if (!win) return;
    win->showSplash();

    if (networkStartup) {
        // External start page: extension proxy/VPN and adblock filters must be
        // ready before the first network request, so start them immediately.
        runStartupWork();
        return;
    }

    // Local start page (new tab, welcome, restored internal tab): keep the
    // splash smooth and only load extension state/background pages/filters
    // after it finishes (or after the first page, when the splash is skipped).
    QPointer<BrowserWindow> winPtr(win);
    QPointer<QTimer> fallback = new QTimer(this);
    fallback->setSingleShot(true);
    connect(fallback, &QTimer::timeout, this, [this]() { runStartupWork(); });
    fallback->start(2000);
    if (winPtr->isSplashActive()) {
        connect(winPtr.data(), &BrowserWindow::splashFinished, this, [this, fallback]() {
            if (fallback) {
                fallback->stop();
                fallback->deleteLater();
            }
            runStartupWork();
        });
    } else {
        connect(winPtr.data(), &BrowserWindow::firstPageLoaded, this, [this, fallback]() {
            if (fallback) {
                fallback->stop();
                fallback->deleteLater();
            }
            QTimer::singleShot(250, this, [this]() { runStartupWork(); });
        });
    }
}

void AppCore::ensurePersistentContext()
{
    if (!m_context) m_context = new BrowserContext(this, false, this);
}

void AppCore::runStartupWork()
{
    if (m_startupWorkStarted) return;
    m_startupWorkStarted = true;
    if (m_extensions) m_extensions->ensureLoaded();
    if (m_runtime) m_runtime->initialize();
    if (m_context) m_context->loadKnownCookies();
    if (m_settings->flag(QStringLiteral("adblock"))) {
        m_adBlocker->reloadAsync(m_settings->str(QStringLiteral("customFilters")),
                                 m_settings->flag(QStringLiteral("filterLists")));
    }
    QTimer::singleShot(1500, this, [this]() {
        if (m_filterUpdater) m_filterUpdater->maybeAutoUpdate();
    });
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
        if (m_searchHistory) m_searchHistory->clear();
    }
    if (m_settings->flag(QStringLiteral("clearOnExit")) || m_restoreUrls != m_settings->list(QStringLiteral("sessionUrls"))) {
        QVariantList l;
        for (const QString& u : m_restoreUrls) l << u;
        m_settings->setValue(QStringLiteral("sessionUrls"), l);
    }
    m_settings->setValue(QStringLiteral("blockedTotal"),
                         static_cast<int>(qMin<quint64>(m_adBlocker->totalBlocked(), 2000000000ULL)));
    if (m_history) m_history->save();
    if (m_searchHistory) m_searchHistory->save();
    if (m_bookmarks) m_bookmarks->save();
    if (m_bookmarkUpdates) m_bookmarkUpdates->shutdown();
    if (m_updates) m_updates->shutdown();
    LocalProxy::instance().shutdown();
    m_settings->saveNow();
}

QString AppCore::searchUrl(const QString& query) const
{
    const QString q = QString::fromLatin1(QUrl::toPercentEncoding(query));
    const QString engine = m_settings->str(QStringLiteral("searchEngine"));
    if (engine == QLatin1String("yandex")) return QStringLiteral("https://yandex.ru/search/?text=%1").arg(q);
    return QStringLiteral("https://www.google.com/search?q=%1").arg(q);
}

bool AppCore::isSearchInput(const QString& input) const
{
    const QString t = input.trimmed();
    if (t.isEmpty()) return false;
    return urlFromInput(t) == QUrl(searchUrl(t));
}

void AppCore::recordSearch(const QString& query)
{
    const QString q = query.trimmed();
    if (q.isEmpty() || !m_searchHistory) return;
    m_searchHistory->addSearch(q, m_settings->str(QStringLiteral("searchEngine")));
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

void AppCore::activateExistingWindow()
{
    BrowserWindow* target = nullptr;
    for (BrowserWindow* w : m_windows) {
        if (w && w->isVisible() && !w->isMinimized()) {
            target = w;
            break;
        }
    }
    if (!target && !m_windows.isEmpty())
        target = m_windows.last();
    if (!target) {
        openWindow({QStringLiteral("deeptiz://newtab")}, false);
        return;
    }
    if (target->isMinimized())
        target->showNormal();
    target->show();
    target->raise();
    target->activateWindow();
}

void AppCore::openExternalArgs(const QStringList& args)
{
    QStringList urls;
    bool privateFlag = false;
    for (int i = 0; i < args.size(); ++i) {
        const QString a = args.at(i);
        if (a == QLatin1String("--private")) {
            privateFlag = true;
            continue;
        }
        if (a == QLatin1String("--url")) {
            if (i + 1 < args.size())
                urls << args.at(++i);
            continue;
        }
        if (a.startsWith(QLatin1String("--url="))) {
            urls << a.mid(6);
            continue;
        }
        if (a.startsWith(QLatin1Char('-')))
            continue;
        urls << a;
    }

    QStringList initial;
    for (const QString& raw : urls) {
        const QString trimmed = raw.trimmed();
        if (trimmed.isEmpty())
            continue;
        const QUrl parsed(trimmed);
        const QString scheme = parsed.scheme().toLower();
        // Custom/OAuth callback schemes go to the OS protocol handler.
        if (parsed.isValid() && !scheme.isEmpty()
            && scheme != QLatin1String("http") && scheme != QLatin1String("https")
            && scheme != QLatin1String("deeptiz") && scheme != QLatin1String("file")
            && scheme != QLatin1String("about") && scheme != QLatin1String("view-source")) {
            QDesktopServices::openUrl(parsed);
            continue;
        }
        initial << urlFromInput(trimmed).toString();
    }

    if (initial.isEmpty()) {
        if (privateFlag) openWindow({QStringLiteral("deeptiz://newtab")},true);
        else activateExistingWindow();
        return;
    }
    if (privateFlag) {
        openWindow(initial,true);
        return;
    }
    BrowserWindow* target=nullptr;
    auto* active=qobject_cast<BrowserWindow*>(QApplication::activeWindow());
    if (active && m_windows.contains(active) && !active->isPrivate()) target=active;
    if (!target)
        for (auto it=m_windows.crbegin();it!=m_windows.crend();++it)
            if (*it && !(*it)->isPrivate() && (*it)->isVisible() && !(*it)->isMinimized()) {target=*it;break;}
    if (!target)
        for (auto it=m_windows.crbegin();it!=m_windows.crend();++it)
            if (*it && !(*it)->isPrivate()) {target=*it;break;}
    if (!target) { openWindow(initial,false); return; }
    QList<QUrl> targets;
    for (const auto& url:initial) targets.append(QUrl(url));
    target->openStartLinks(targets);
    if (target->isMinimized()) target->showNormal();
    target->show(); target->raise(); target->activateWindow();
}

BrowserWindow* AppCore::openWindow(const QStringList& urls, bool privateMode, bool deferInitial)
{
    auto* w = new BrowserWindow(this, privateMode, nullptr, deferInitial);
    w->setAttribute(Qt::WA_DeleteOnClose, true);
    m_windows.append(w);
    updateBookmarkSession();
    connect(w, &QObject::destroyed, this, [this, w]() {
        m_windows.removeAll(w);
        updateBookmarkSession();
        if (m_windows.isEmpty() && !m_restarting) {
            QTimer::singleShot(0, qApp, &QCoreApplication::quit);
        }
    });
    w->show();
    if (!deferInitial) {
        if (!privateMode) ensurePersistentContext();
        w->createContextIfNeeded();
        w->openInitial(urls);
    }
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
    if (m_searchHistory) m_searchHistory->save();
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
        if (m_searchHistory) m_searchHistory->clear();
    }
    if (all) {
        QFile::remove(dt::configDir() + QStringLiteral("/ai_memory.json"));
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
    ui[QStringLiteral("searchHistoryCount")] = m_searchHistory ? m_searchHistory->count() : 0;
    ui[QStringLiteral("bookmarkCount")] = m_bookmarks->count();
    ui[QStringLiteral("downloadsDir")] = downloadsDir();
    return ui;
}
