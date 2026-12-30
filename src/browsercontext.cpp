#include "browsercontext.h"
#include "fonts.h"
#include "extensionmanager.h"
#include "adblocker.h"
#include "appcore.h"
#include "downloadmanager.h"
#include "internalpages.h"
#include "requestinterceptor.h"
#include "settings.h"
#include "util.h"

#include <QDateTime>
#include <QDir>
#include <cstdio>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkCookie>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QHash>
#include <QSet>
#include <QTimer>
#include <QSysInfo>
#include <QWebEngineCookieStore>
#include <QWebEngineDownloadRequest>
#include <QWebEngineProfile>
#include <QWebEngineScript>
#include <QWebEngineScriptCollection>
#include <QWebEngineSettings>


namespace {

bool isGoogleOwnedCookieHost(QString h)
{
    h = h.trimmed().toLower();
    if (h.startsWith(QLatin1Char('.'))) h.remove(0, 1);
    if (h.isEmpty()) return false;
    auto suffix = [&h](const char* d) {
        const QString s = QString::fromLatin1(d);
        return h == s || h.endsWith(QLatin1Char('.') + s);
    };
    return suffix("google.com") || suffix("google.ru") || suffix("google.co.uk")
           || suffix("google.de") || suffix("google.kz") || suffix("google.by")
           || suffix("google.pl") || suffix("google.com.ua") || suffix("google.com.tr")
           || suffix("youtube.com") || suffix("youtu.be") || suffix("youtube-nocookie.com")
           || suffix("gstatic.com") || suffix("googleusercontent.com")
           || suffix("googleapis.com") || suffix("ggpht.com") || suffix("ytimg.com")
           || suffix("googlevideo.com");
}

bool isGoogleAuthHost(const QString& hIn)
{
    const QString h = hIn.trimmed().toLower();
    return h.startsWith(QLatin1String("accounts.google."))
           || h.startsWith(QLatin1String("consent.google."))
           || h.startsWith(QLatin1String("myaccount.google."))
           || h.startsWith(QLatin1String("accounts.youtube."))
           || h.startsWith(QLatin1String("consent.youtube."));
}

QString chromePlatformName()
{
#if defined(Q_OS_WIN)
    return QStringLiteral("Windows");
#elif defined(Q_OS_MACOS)
    return QStringLiteral("macOS");
#else
    return QStringLiteral("Linux");
#endif
}
QString chromePlatformVersion()
{
#if defined(Q_OS_WIN)
    return QStringLiteral("10.0.0");
#elif defined(Q_OS_MACOS)
    return QStringLiteral("10.15.7");
#else
    QString kernel = QSysInfo::kernelVersion();
    const int dash = kernel.indexOf(QLatin1Char('-'));
    if (dash > 0) kernel = kernel.left(dash);
    const QStringList parts = kernel.split(QLatin1Char('.'), Qt::SkipEmptyParts);
    if (parts.size() >= 3) return parts.mid(0, 3).join(QLatin1Char('.'));
    if (!parts.isEmpty()) return parts.join(QLatin1Char('.'));
    return QStringLiteral("6.8.0");
#endif
}

// QtWebEngine's built-in UA contains a generic reduced Chrome version such as
// Chrome/140.0.0.0. Real Chrome reports the same reduced UA string, but its
// high-entropy client hints (navigator.userAgentData / Sec-CH-UA-Full-Version)
// contain a real non-zero build/patch version. Google sign-in rejects the
// generic version with "This browser or app may not be secure".
QString normalizeModernChromeUa(const QString& ua)
{
    // Qt 6.8.3 WebEngine reports Chromium 122, which Google sign-in rejects as
    // an outdated/unsupported browser ("This browser or app may not be secure").
    // Keep the real platform string but present a modern reduced Chrome version.
    static const QRegularExpression re(QStringLiteral("Chrome/([0-9]+(?:\\.[0-9]+)*)"));
    const QRegularExpressionMatch m = re.match(ua);
    if (!m.hasMatch()) return ua;
    const int major = m.captured(1).section(QLatin1Char('.'), 0, 0).toInt();
    if (major <= 0 || major >= 140) return ua;
    QString out = ua;
    out.replace(m.capturedStart(0), m.capturedLength(0), QStringLiteral("Chrome/140.0.0.0"));
    return out;
}

QString realisticChromeFullVersion(const QString& majorStr)
{
    bool ok = false;
    const int major = majorStr.toInt(&ok);
    if (!ok || major <= 0) return QStringLiteral("140.0.7339.264");
    static const QHash<int, QString> known = {
        { 120, QStringLiteral("120.0.6099.224") },
        { 121, QStringLiteral("121.0.6167.185") },
        { 122, QStringLiteral("122.0.6261.129") },
        { 123, QStringLiteral("123.0.6312.122") },
        { 124, QStringLiteral("124.0.6367.201") },
        { 125, QStringLiteral("125.0.6422.142") },
        { 126, QStringLiteral("126.0.6478.182") },
        { 127, QStringLiteral("127.0.6533.120") },
        { 128, QStringLiteral("128.0.6613.138") },
        { 129, QStringLiteral("129.0.6668.100") },
        { 130, QStringLiteral("130.0.6723.117") },
        { 131, QStringLiteral("131.0.6778.205") },
        { 132, QStringLiteral("132.0.6834.160") },
        { 133, QStringLiteral("133.0.6943.142") },
        { 134, QStringLiteral("134.0.6998.177") },
        { 135, QStringLiteral("135.0.7049.115") },
        { 136, QStringLiteral("136.0.7103.114") },
        { 137, QStringLiteral("137.0.7151.120") },
        { 138, QStringLiteral("138.0.7204.169") },
        { 139, QStringLiteral("139.0.7258.155") },
        { 140, QStringLiteral("140.0.7339.264") },
        { 141, QStringLiteral("141.0.7390.123") },
        { 142, QStringLiteral("142.0.7444.176") },
        { 143, QStringLiteral("143.0.7499.170") },
        { 144, QStringLiteral("144.0.7559.132") },
        { 145, QStringLiteral("145.0.7632.116") },
        { 146, QStringLiteral("146.0.7680.154") }
    };
    const auto it = known.constFind(major);
    if (it != known.constEnd()) return it.value();
    const int build = 6000 + (major % 100) * 11;
    const int patch = 100 + (major % 70);
    return QStringLiteral("%1.0.%2.%3").arg(major).arg(build).arg(patch);
}

QString cookieKey(const QNetworkCookie& c)
{
    return c.domain().toLower() + QLatin1Char('|') + c.path() + QLatin1Char('|') + QString::fromUtf8(c.name());
}

bool isGoogleAuthCookie(const QNetworkCookie& c)
{
    if (!isGoogleOwnedCookieHost(c.domain())) return false;
    static const QSet<QString> keep = {
        QStringLiteral("NID"), QStringLiteral("AEC"), QStringLiteral("CONSENT"),
        QStringLiteral("SOCS"), QStringLiteral("SEARCH_SAMESITE"), QStringLiteral("DV"),
        QStringLiteral("PREF"), QStringLiteral("VISITOR_INFO1_LIVE"),
        QStringLiteral("VISITOR_PRIVACY_METADATA"),
        QStringLiteral("SNID"), QStringLiteral("YSC")
    };
    return !keep.contains(QString::fromUtf8(c.name()));
}

} // namespace

namespace {

void deleteNamedCookie(QWebEngineCookieStore* store, const QString& domain, const QString& path, const char* name)
{
    if (!store) return;
    QNetworkCookie c{QByteArray(name), QByteArray()};
    c.setDomain(domain);
    c.setPath(path);
    QString host = domain;
    if (host.startsWith(QLatin1Char('.'))) host.remove(0, 1);
    if (host.isEmpty()) return;
    store->deleteCookie(c, QUrl(QStringLiteral("https://") + host + QLatin1Char('/')));
}

} // namespace

BrowserContext::BrowserContext(AppCore* core, bool privateMode, QObject* parent)
    : QObject(parent), m_core(core), m_private(privateMode)
{
    if (m_private) {
        m_profile = new QWebEngineProfile(this);
    } else {
        QDir().mkpath(dt::dataDir() + QStringLiteral("/profile"));
        QDir().mkpath(dt::dataDir() + QStringLiteral("/cache"));
        m_profile = new QWebEngineProfile(QStringLiteral("deeptiz"), this);
        m_profile->setPersistentStoragePath(dt::dataDir() + QStringLiteral("/profile"));
        m_profile->setCachePath(dt::dataDir() + QStringLiteral("/cache"));
        m_profile->setHttpCacheType(QWebEngineProfile::DiskHttpCache);
        m_profile->setPersistentCookiesPolicy(QWebEngineProfile::AllowPersistentCookies);
        m_profile->setHttpCacheMaximumSize(256 * 1024 * 1024);
    }
    m_profile->setPersistentPermissionsPolicy(QWebEngineProfile::PersistentPermissionsPolicy::StoreInMemory);
    m_profile->setHttpAcceptLanguage(QStringLiteral("en-US,en;q=0.9"));
    m_profile->setSpellCheckEnabled(false);
    m_profile->setPushServiceEnabled(false);

    QString ua = m_profile->httpUserAgent();
    ua.remove(QRegularExpression(QStringLiteral("\\s*QtWebEngine/[^\\s]+")));
    m_cleanDefaultUa = normalizeModernChromeUa(ua.simplified());
    if (m_cleanDefaultUa.isEmpty())
        m_cleanDefaultUa = dt::defaultChromeUa(QStringLiteral("140.0.0.0"));
    m_chromeMajor = QStringLiteral("140");
    m_chromeFull = QStringLiteral("140.0.0.0");
    m_fpSeed = QRandomGenerator::global()->generate();

    m_handler = new InternalSchemeHandler(m_core->extensions(), this, [this]() -> QByteArray {
        if (!m_core || !m_core->settings()) return {};
        QVariantMap s;
        s[QStringLiteral("settings")] = m_core->settings()->all();
        QVariantMap ui = m_core->buildUiState();
        ui[QStringLiteral("private")] = m_private;
        s[QStringLiteral("ui")] = ui;
        return QJsonDocument::fromVariant(s).toJson(QJsonDocument::Compact);
    });
    m_profile->installUrlSchemeHandler(QByteArrayLiteral("deeptiz"), m_handler);

    m_interceptor = new RequestInterceptor(m_core, this);
    m_interceptor->setChromeInfo(m_chromeMajor.toLatin1(), m_chromeFull.toLatin1(), chromePlatformName().toLatin1(), chromePlatformVersion().toLatin1());
    m_profile->setUrlRequestInterceptor(m_interceptor);

    connect(m_profile, &QWebEngineProfile::downloadRequested, this, [this](QWebEngineDownloadRequest* download) {
        if (m_core && m_core->downloads()) m_core->downloads()->handleDownload(download);
    });

    connect(m_profile->cookieStore(), &QWebEngineCookieStore::cookieAdded, this, [this](const QNetworkCookie& c) {
        m_knownCookies.insert(cookieKey(c), c);
        if (qEnvironmentVariableIsSet("DEEPTIZ_DEBUG")) std::fprintf(stderr, "[DeepTiz] cookieAdded %s %s known=%d\n", qPrintable(c.domain()), c.name().constData(), int(m_knownCookies.size()));
    });
    connect(m_profile->cookieStore(), &QWebEngineCookieStore::cookieRemoved, this, [this](const QNetworkCookie& c) {
        m_knownCookies.remove(cookieKey(c));
    });
    m_profile->cookieStore()->setCookieFilter([this](const QWebEngineCookieStore::FilterRequest& req) {
        if (!m_core || !m_core->settings()->flag(QStringLiteral("blockThirdPartyCookies"))) return true;
        if (req.thirdParty) {
            const QString oh = req.origin.host().toLower();
            const QString fh = req.firstPartyUrl.host().toLower();
            // Любые капчи и challenge-фреймы (reCAPTCHA, Turnstile, hCaptcha,
            // Arkose, GeeTest, SmartCaptcha, Cloudflare) должны получать свои
            // cookies даже при включённой блокировке сторонних cookies.
            if (dt::isCaptchaOrChallengeUrl(req.origin) || dt::isCaptchaOrChallengeUrl(req.firstPartyUrl))
                return true;
            // Виджеты проверки и вход в Google/YouTube (accounts.google.com ↔
            // accounts.youtube.com) должны сохранять свои cookies, иначе Google
            // выдаёт CookieMismatch и не даёт войти в аккаунт.
            if (oh.contains(QLatin1String("captcha")) || oh.contains(QLatin1String("recaptcha"))
                || oh.endsWith(QLatin1String("yandexcloud.net"))) {
                return true;
            }
            // All Google-owned pairs and the Google/YouTube auth hops must keep
            // cookies. Auth hops are also allowed when embedded in another site
            // (Sign in with Google / accounts.youtube.com SetSID iframe).
            if (isGoogleOwnedCookieHost(oh) && (isGoogleOwnedCookieHost(fh) || fh.isEmpty()))
                return true;
            if (isGoogleAuthHost(oh) || isGoogleAuthHost(fh)) return true;
            // Яндекс (паспорт/поиск/облако) тоже обменивается cookie между своими
            // доменами — иначе вход в аккаунт Яндекс ломается при блокировке сторонних cookie.
            auto yandexOwned = [](const QString& h) {
                return h == QLatin1String("yandex.ru") || h.endsWith(QLatin1String(".yandex.ru"))
                       || h == QLatin1String("yandex.com") || h.endsWith(QLatin1String(".yandex.com"))
                       || h == QLatin1String("yandex.net") || h.endsWith(QLatin1String(".yandex.net"))
                       || h == QLatin1String("yandex.by") || h.endsWith(QLatin1String(".yandex.by"))
                       || h == QLatin1String("yandex.kz") || h.endsWith(QLatin1String(".yandex.kz"))
                       || h == QLatin1String("ya.ru") || h.endsWith(QLatin1String(".ya.ru"));
            };
            if (yandexOwned(oh) && yandexOwned(fh)) return true;
            return false;
        }
        return true;
    });

    applyUserAgent();
    applySettings();
    applyScripts();
    if (m_core && m_core->extensions()) {
        connect(m_core->extensions(), &ExtensionManager::changed, this, &BrowserContext::refreshExtensions);
    }
}

BrowserContext::~BrowserContext()
{
    if (m_interceptor) m_profile->setUrlRequestInterceptor(nullptr);
}

void BrowserContext::applyUserAgent()
{
    if (!m_profile) return;
    QString custom = m_core ? m_core->settings()->str(QStringLiteral("customUserAgent")).trimmed() : QString();
    const QString activeUa = normalizeModernChromeUa(custom.isEmpty() ? m_cleanDefaultUa : custom);
    m_profile->setHttpUserAgent(activeUa);

    // Client hints and JS userAgentData follow the effective Chrome version.
    const QRegularExpression chromeRe(QStringLiteral("Chrome/([0-9]+(?:\\.[0-9]+)*)"));
    const QRegularExpressionMatch cm = chromeRe.match(activeUa);
    const QString fullMatch = cm.hasMatch() ? cm.captured(1) : QString();
    const QString major = !fullMatch.isEmpty() ? fullMatch.section(QLatin1Char('.'), 0, 0)
                                               : QStringLiteral("140");
    m_chromeMajor = major;
    bool hasNonZeroBuild = false;
    if (!fullMatch.isEmpty()) {
        const QStringList segs = fullMatch.split(QLatin1Char('.'));
        for (int i = 1; i < segs.size(); ++i) {
            if (segs.at(i).toInt() != 0) { hasNonZeroBuild = true; break; }
        }
    }
    // QtWebEngine ships a reduced UA (Chrome/140.0.0.0). Keep the reduced UA
    // string (real Chrome uses it too) but expose a realistic full version in
    // high-entropy client hints so Google sign-in does not flag the browser.
    m_chromeFull = hasNonZeroBuild ? fullMatch : realisticChromeFullVersion(major);
    if (m_interceptor) m_interceptor->setChromeInfo(m_chromeMajor.toLatin1(), m_chromeFull.toLatin1(), chromePlatformName().toLatin1(), chromePlatformVersion().toLatin1());
}

void BrowserContext::applySettings()
{
    Settings* s = m_core->settings();
    QWebEngineSettings* ws = m_profile->settings();
    ws->setAttribute(QWebEngineSettings::AutoLoadImages, true);
    ws->setAttribute(QWebEngineSettings::JavascriptEnabled, true);
    ws->setAttribute(QWebEngineSettings::JavascriptCanOpenWindows, true);
    ws->setAttribute(QWebEngineSettings::JavascriptCanAccessClipboard, false);
    ws->setAttribute(QWebEngineSettings::JavascriptCanPaste, false);
    ws->setAttribute(QWebEngineSettings::LocalStorageEnabled, true);
    ws->setAttribute(QWebEngineSettings::LocalContentCanAccessRemoteUrls, false);
    ws->setAttribute(QWebEngineSettings::LocalContentCanAccessFileUrls, true);
    ws->setAttribute(QWebEngineSettings::HyperlinkAuditingEnabled, !s->flag(QStringLiteral("disableHyperlinkAudit")));
    ws->setAttribute(QWebEngineSettings::DnsPrefetchEnabled, s->flag(QStringLiteral("dnsPrefetch")));
    ws->setAttribute(QWebEngineSettings::FullScreenSupportEnabled, true);
    ws->setAttribute(QWebEngineSettings::PdfViewerEnabled, true);
    ws->setAttribute(QWebEngineSettings::PluginsEnabled, false);
    ws->setAttribute(QWebEngineSettings::WebGLEnabled, true);
    ws->setAttribute(QWebEngineSettings::Accelerated2dCanvasEnabled, true);
    ws->setAttribute(QWebEngineSettings::AllowRunningInsecureContent, false);
    ws->setAttribute(QWebEngineSettings::WebRTCPublicInterfacesOnly, true);
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
    ws->setAttribute(QWebEngineSettings::BackForwardCacheEnabled, false);
#endif
    // Плавную прокрутку колесика делает BrowserView (покадровая подача дельты),
    // поэтому встроенный скролл-аниматор Chromium отключаем — иначе двойное
    // сглаживание ощущается как рывки на ~30 fps.
    ws->setAttribute(QWebEngineSettings::ScrollAnimatorEnabled, false);
    ws->setAttribute(QWebEngineSettings::ShowScrollBars, true);
    ws->setAttribute(QWebEngineSettings::FocusOnNavigationEnabled, true);
}

void BrowserContext::installChromeCompatScript()
{
    auto* scripts = m_profile->scripts();
    for (const QWebEngineScript& old : scripts->find(QStringLiteral("DeepTizChromeCompat"))) {
        scripts->remove(old);
    }
    const QString platform = chromePlatformName();
    const QString platformVersion = chromePlatformVersion();
    const QString key = m_chromeMajor + QLatin1Char('|') + m_chromeFull + QLatin1Char('|')
                        + platform + QLatin1Char('|') + platformVersion;
    m_lastStealthKey = key;
    QFile f(QStringLiteral(":/scripts/stealth.js"));
    if (!f.open(QIODevice::ReadOnly)) return;
    QString src = QString::fromUtf8(f.readAll());
    const QJsonObject cfg{
        { QStringLiteral("major"), m_chromeMajor },
        { QStringLiteral("fullVersion"), m_chromeFull },
        { QStringLiteral("platform"), platform },
        { QStringLiteral("platformVersion"), platformVersion }
    };
    src.replace(QStringLiteral("/*__CONFIG__*/"), QString::fromUtf8(QJsonDocument(cfg).toJson(QJsonDocument::Compact)));

    QWebEngineScript script;
    script.setName(QStringLiteral("DeepTizChromeCompat"));
    script.setSourceCode(src);
    script.setInjectionPoint(QWebEngineScript::DocumentCreation);
    script.setWorldId(QWebEngineScript::MainWorld);
    script.setRunsOnSubFrames(true);
    scripts->insert(script);
}

void BrowserContext::installAntiFingerprintScript()
{
    auto* scripts = m_profile->scripts();
    for (const QWebEngineScript& old : scripts->find(QStringLiteral("DeepTizAntiFingerprint"))) {
        scripts->remove(old);
    }
    const bool antiFp = m_core->settings()->flag(QStringLiteral("antiFingerprint"));
    const bool noRtc = m_core->settings()->flag(QStringLiteral("disableWebRTC"));
    const QString platform = chromePlatformName();
    const QString antiKey = QString::number(antiFp) + QLatin1Char('|') + QString::number(noRtc)
                            + QLatin1Char('|') + QString::number(m_fpSeed) + QLatin1Char('|') + platform;
    m_lastAntiKey = antiKey;
    if (!antiFp && !noRtc) return;

    QFile f(QStringLiteral(":/scripts/antifp.js"));
    if (!f.open(QIODevice::ReadOnly)) return;
    QString src = QString::fromUtf8(f.readAll());
    const QJsonObject cfg{
        { QStringLiteral("antiFp"), antiFp },
        { QStringLiteral("noWebRtc"), noRtc },
        { QStringLiteral("seed"), static_cast<double>(m_fpSeed) },
        { QStringLiteral("platform"), platform }
    };
    src.replace(QStringLiteral("/*__CONFIG__*/"), QString::fromUtf8(QJsonDocument(cfg).toJson(QJsonDocument::Compact)));

    QWebEngineScript script;
    script.setName(QStringLiteral("DeepTizAntiFingerprint"));
    script.setSourceCode(src);
    script.setInjectionPoint(QWebEngineScript::DocumentCreation);
    script.setWorldId(QWebEngineScript::MainWorld);
    script.setRunsOnSubFrames(true);
    scripts->insert(script);
}

QJsonObject BrowserContext::typingConfig() const
{
    Settings* s = m_core ? m_core->settings() : nullptr;
    const bool animate = s && s->flag(QStringLiteral("typingAnimation")) && s->flag(QStringLiteral("animations"));
    QJsonObject o;
    o.insert(QStringLiteral("animate"), animate);
    o.insert(QStringLiteral("style"), s ? s->str(QStringLiteral("typingStyle")) : QStringLiteral("rise"));
    o.insert(QStringLiteral("sound"), s && s->flag(QStringLiteral("typingSoundEnabled")));
    o.insert(QStringLiteral("soundKind"), s ? s->str(QStringLiteral("typingSound")) : QStringLiteral("creamy"));
    o.insert(QStringLiteral("volume"), (s ? s->num(QStringLiteral("typingSoundVolume"), 35) : 35) / 100.0);
    return o;
}

void BrowserContext::installTypingScript()
{
    if (!m_profile) return;
    auto* scripts = m_profile->scripts();
    for (const QWebEngineScript& old : scripts->find(QStringLiteral("DeepTizTypingFX"))) {
        scripts->remove(old);
    }
    const QString json = QString::fromUtf8(QJsonDocument(typingConfig()).toJson(QJsonDocument::Compact));
    m_lastTypingKey = json;
    QFile f(QStringLiteral(":/scripts/typingfx.js"));
    if (!f.open(QIODevice::ReadOnly)) return;
    QString src = QString::fromUtf8(f.readAll());
    src.replace(QStringLiteral("/*__CONFIG__*/"), json);
    QWebEngineScript script;
    script.setName(QStringLiteral("DeepTizTypingFX"));
    script.setSourceCode(src);
    script.setInjectionPoint(QWebEngineScript::DocumentCreation);
    script.setWorldId(QWebEngineScript::MainWorld);
    script.setRunsOnSubFrames(true);
    scripts->insert(script);
}

void BrowserContext::refreshTypingScript()
{
    installTypingScript();
}

QString BrowserContext::typingUpdateScript() const
{
    const QString json = QString::fromUtf8(QJsonDocument(typingConfig()).toJson(QJsonDocument::Compact));
    return QStringLiteral("window.__dtTypingSet && window.__dtTypingSet(%1);").arg(json);
}

QJsonObject BrowserContext::fontConfig() const
{
    Settings* s = m_core ? m_core->settings() : nullptr;
    const QString id = Fonts::normalizeId(s ? s->str(QStringLiteral("uiFont")) : QStringLiteral("inter"));
    QJsonObject o;
    o.insert(QStringLiteral("id"), id);
    const bool enabled = id != QLatin1String("inter");
    o.insert(QStringLiteral("enabled"), enabled);
    if (enabled) {
        const QByteArray woff = Fonts::webFontData(id);
        o.insert(QStringLiteral("data"), QString::fromLatin1(woff.toBase64()));
    }
    return o;
}

void BrowserContext::installFontScript()
{
    if (!m_profile) return;
    auto* scripts = m_profile->scripts();
    for (const QWebEngineScript& old : scripts->find(QStringLiteral("DeepTizFontFX"))) {
        scripts->remove(old);
    }
    Settings* s = m_core ? m_core->settings() : nullptr;
    const QString id = Fonts::normalizeId(s ? s->str(QStringLiteral("uiFont")) : QStringLiteral("inter"));
    m_lastFontKey = id;
    const QString json = QString::fromUtf8(QJsonDocument(fontConfig()).toJson(QJsonDocument::Compact));
    QFile f(QStringLiteral(":/scripts/fontfx.js"));
    if (!f.open(QIODevice::ReadOnly)) return;
    QString src = QString::fromUtf8(f.readAll());
    src.replace(QStringLiteral("/*__CONFIG__*/"), json);
    QWebEngineScript script;
    script.setName(QStringLiteral("DeepTizFontFX"));
    script.setSourceCode(src);
    script.setInjectionPoint(QWebEngineScript::DocumentCreation);
    script.setWorldId(QWebEngineScript::MainWorld);
    script.setRunsOnSubFrames(true);
    scripts->insert(script);
}

void BrowserContext::refreshFontScript()
{
    installFontScript();
}

QString BrowserContext::fontUpdateScript() const
{
    const QString json = QString::fromUtf8(QJsonDocument(fontConfig()).toJson(QJsonDocument::Compact));
    return QStringLiteral("window.__dtFontSet && window.__dtFontSet(%1);").arg(json);
}

void BrowserContext::applyScripts()
{
    installChromeCompatScript();
    installAntiFingerprintScript();
    installTypingScript();
    installFontScript();
    installExtensionScripts();
}

void BrowserContext::refreshExtensions()
{
    if (!m_profile) return;
    installExtensionScripts();
}

void BrowserContext::installExtensionScripts()
{
    if (!m_profile) return;
    auto* scripts = m_profile->scripts();
    for (const QString& name : std::as_const(m_extensionScriptNames)) {
        const QList<QWebEngineScript> found = scripts->find(name);
        for (const QWebEngineScript& old : found) scripts->remove(old);
    }
    m_extensionScriptNames.clear();
    if (m_private || !m_core || !m_core->extensions()) return;
    for (const ExtensionInjectScript& inject : m_core->extensions()->injectionScripts()) {
        QWebEngineScript script;
        script.setName(inject.name);
        script.setSourceCode(inject.source);
        QWebEngineScript::InjectionPoint point = QWebEngineScript::DocumentReady;
        if (inject.runAt == QLatin1String("document_start")) point = QWebEngineScript::DocumentCreation;
        else if (inject.runAt == QLatin1String("document_idle")) point = QWebEngineScript::Deferred;
        script.setInjectionPoint(point);
        script.setWorldId(QWebEngineScript::ApplicationWorld);
        script.setRunsOnSubFrames(inject.allFrames);
        scripts->insert(script);
        m_extensionScriptNames.append(inject.name);
    }
}

void BrowserContext::loadKnownCookies()
{
    if (m_profile && m_profile->cookieStore()) m_profile->cookieStore()->loadAllCookies();
}

void BrowserContext::clearGoogleAuthCookies(std::function<void()> done)
{
    if (!m_profile || !m_profile->cookieStore()) {
        if (done) done();
        return;
    }
    QWebEngineCookieStore* store = m_profile->cookieStore();
    static const QStringList domains = {
        QStringLiteral(".google.com"), QStringLiteral("google.com"), QStringLiteral("www.google.com"),
        QStringLiteral(".accounts.google.com"), QStringLiteral("accounts.google.com"),
        QStringLiteral(".mail.google.com"), QStringLiteral("mail.google.com"),
        QStringLiteral(".chromewebstore.google.com"), QStringLiteral("chromewebstore.google.com"),
        QStringLiteral(".contacts.google.com"), QStringLiteral("contacts.google.com"),
        QStringLiteral(".gds.google.com"), QStringLiteral("gds.google.com"),
        QStringLiteral(".ogs.google.com"), QStringLiteral("ogs.google.com"),
        QStringLiteral(".addons-pa.clients6.google.com"), QStringLiteral("addons-pa.clients6.google.com"),
        QStringLiteral(".workspace.google.com"), QStringLiteral("workspace.google.com"),
        QStringLiteral(".youtube.com"), QStringLiteral("youtube.com"),
        QStringLiteral(".google.ru"), QStringLiteral("google.ru")
    };
    static const QList<QByteArray> names = {
        QByteArrayLiteral("SID"), QByteArrayLiteral("HSID"), QByteArrayLiteral("SSID"),
        QByteArrayLiteral("APISID"), QByteArrayLiteral("SAPISID"), QByteArrayLiteral("LSID"),
        QByteArrayLiteral("SIDCC"), QByteArrayLiteral("ACCOUNT_CHOOSER"), QByteArrayLiteral("OSID"),
        QByteArrayLiteral("OTZ"), QByteArrayLiteral("SMSV"), QByteArrayLiteral("COMPASS"),
        QByteArrayLiteral("LOGIN_INFO"), QByteArrayLiteral("__Secure-1PSID"),
        QByteArrayLiteral("__Secure-3PSID"), QByteArrayLiteral("__Secure-1PAPISID"),
        QByteArrayLiteral("__Secure-3PAPISID"), QByteArrayLiteral("__Secure-1PSIDCC"),
        QByteArrayLiteral("__Secure-3PSIDCC"), QByteArrayLiteral("__Secure-1PSIDTS"),
        QByteArrayLiteral("__Secure-3PSIDTS"), QByteArrayLiteral("__Secure-OSID"),
        QByteArrayLiteral("__Host-1PLSID"), QByteArrayLiteral("__Host-3PLSID"),
        QByteArrayLiteral("__Host-GAPS"), QByteArrayLiteral("__Secure-ENID"), QByteArrayLiteral("ENID")
    };
    for (const QString& d : domains) {
        for (const QByteArray& n : names) {
            deleteNamedCookie(store, d, QStringLiteral("/"), n.constData());
            if (n == QByteArrayLiteral("COMPASS")) {
                deleteNamedCookie(store, d, QStringLiteral("/mail"), n.constData());
                deleteNamedCookie(store, d, QStringLiteral("/mail/u/0"), n.constData());
                deleteNamedCookie(store, d, QStringLiteral("/sync/u/0"), n.constData());
            }
        }
    }
    // Also remove every known Google/YouTube auth cookie regardless of its
    // exact domain/path (accounts.google.com, accounts.youtube.com, country
    // domains, __Host-/__Secure- variants) to fully break a CookieMismatch loop.
    for (auto it = m_knownCookies.constBegin(); it != m_knownCookies.constEnd(); ++it) {
        const QNetworkCookie& c = it.value();
        if (!isGoogleAuthCookie(c)) continue;
        QString host = c.domain().toLower();
        if (host.startsWith(QLatin1Char('.'))) host.remove(0, 1);
        if (host.isEmpty()) continue;
        store->deleteCookie(c, QUrl(QStringLiteral("https://") + host + QLatin1Char('/')));
    }
    QTimer::singleShot(480, this, [done]() { if (done) done(); });
}

void BrowserContext::refreshFromSettings()
{
    if (!m_profile) return;
    Settings* s = m_core->settings();
    const QString custom = s->str(QStringLiteral("customUserAgent")).trimmed();
    const QString activeUa = normalizeModernChromeUa(custom.isEmpty() ? m_cleanDefaultUa : custom);
    const bool uaChanged = activeUa != m_profile->httpUserAgent();
    if (uaChanged) applyUserAgent();

    applySettings();

    const QString stealthKey = m_chromeMajor + QLatin1Char('|') + m_chromeFull + QLatin1Char('|')
                               + chromePlatformName() + QLatin1Char('|') + chromePlatformVersion();
    const bool antiFp = s->flag(QStringLiteral("antiFingerprint"));
    const bool noRtc = s->flag(QStringLiteral("disableWebRTC"));
    const QString antiKey = QString::number(antiFp) + QLatin1Char('|') + QString::number(noRtc)
                            + QLatin1Char('|') + QString::number(m_fpSeed) + QLatin1Char('|') + chromePlatformName();
    if (uaChanged || stealthKey != m_lastStealthKey) installChromeCompatScript();
    if (antiKey != m_lastAntiKey) installAntiFingerprintScript();
    const QString typingKey = QString::fromUtf8(QJsonDocument(typingConfig()).toJson(QJsonDocument::Compact));
    if (typingKey != m_lastTypingKey) installTypingScript();
    const QString fontKey = Fonts::normalizeId(s->str(QStringLiteral("uiFont")));
    if (fontKey != m_lastFontKey) installFontScript();
    if (m_interceptor) m_interceptor->refreshSettings();
}
