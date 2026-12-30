#include "settings.h"

#include <cstdio>
#include "theme.h"
#include "i18n.h"
#include "fonts.h"
#include "util.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QSettings>
#include <QtGlobal>

namespace {

QString settingsPath()
{
    return dt::configDir() + QStringLiteral("/settings.json");
}

const QSet<QString>& privacyKeys()
{
    static const QSet<QString> keys = {
        QStringLiteral("adblock"), QStringLiteral("filterLists"),
        QStringLiteral("blockThirdPartyCookies"), QStringLiteral("blockThirdPartyRequests"),
        QStringLiteral("stripTrackingParams"), QStringLiteral("httpsOnly"),
        QStringLiteral("antiFingerprint"), QStringLiteral("disableWebRTC"),
        QStringLiteral("trimReferrer"), QStringLiteral("sendDNT"),
        QStringLiteral("denyPermissions"), QStringLiteral("blockPopups"),
        QStringLiteral("disableHyperlinkAudit"), QStringLiteral("dnsPrefetch"),
        QStringLiteral("clearOnExit")
    };
    return keys;
}

bool isPrivacyPresetName(const QString& name)
{
    return name == QLatin1String("standard") || name == QLatin1String("strict")
        || name == QLatin1String("maximum") || name == QLatin1String("custom");
}

bool valuesMatchPreset(const QVariantMap& values, const QString& name)
{
    const QVariantMap def = Settings::defaults();
    for (const QString& k : privacyKeys()) {
        bool expected = def.value(k).toBool();
        if (name == QLatin1String("strict") || name == QLatin1String("maximum")) {
            if (k == QLatin1String("trimReferrer") || k == QLatin1String("disableWebRTC")
                || k == QLatin1String("blockPopups")) expected = true;
            if (k == QLatin1String("dnsPrefetch")) expected = false;
        }
        if (name == QLatin1String("maximum")
            && (k == QLatin1String("blockThirdPartyRequests") || k == QLatin1String("clearOnExit"))) {
            expected = true;
        }
        if (values.value(k).toBool() != expected) return false;
    }
    return true;
}

QString detectPrivacyPreset(const QVariantMap& values)
{
    static const QStringList names = { QStringLiteral("standard"), QStringLiteral("strict"), QStringLiteral("maximum") };
    for (const QString& name : names) {
        if (valuesMatchPreset(values, name)) return name;
    }
    return QStringLiteral("custom");
}

quint16 g_internalProxyPort = 0;

const QSet<QString>& restartKeySet()
{
    static const QSet<QString> keys = {
        QStringLiteral("proxyMode"), QStringLiteral("proxyHost"), QStringLiteral("proxyPort"),
        QStringLiteral("dohEnabled"), QStringLiteral("dohProvider"), QStringLiteral("dohUrl")
    };
    return keys;
}

} // namespace

void Settings::setInternalProxyPort(quint16 port)
{
    g_internalProxyPort = port;
}

Settings::Settings(QObject* parent)
    : QObject(parent)
    , m_values(defaults())
{
    m_saveTimer = new QTimer(this);
    m_saveTimer->setSingleShot(true);
    m_saveTimer->setInterval(300);
    connect(m_saveTimer, &QTimer::timeout, this, &Settings::saveNow);

    const QVariantMap disk = peek();
    for (auto it = disk.constBegin(); it != disk.constEnd(); ++it) {
        if (m_values.contains(it.key())) m_values[it.key()] = coerce(it.key(), it.value());
    }
    // Persist only the two retired font selections after reading an older profile;
    // all other font choices and settings keep the existing coercion path.
    const QString previousFont = disk.value(QStringLiteral("uiFont")).toString();
    if (previousFont == QLatin1String("terraria") || previousFont == QLatin1String("minecraft")) {
        m_saveTimer->start();
    }
    // Presets used to exist only as a derived combination of 15 booleans.
    // Persist the selected preset explicitly (migrating old settings) so the
    // protection level is restored reliably after the browser is reopened.
    const QString savedPreset = disk.value(QStringLiteral("privacyPreset")).toString();
    if (isPrivacyPresetName(savedPreset)) {
        const QString preset = m_values.value(QStringLiteral("privacyPreset")).toString();
        if (preset != QLatin1String("custom") && !valuesMatchPreset(m_values, preset)) {
            m_values[QStringLiteral("privacyPreset")] = QStringLiteral("custom");
            if (!disk.isEmpty()) m_saveTimer->start();
        }
    } else if (!disk.isEmpty()) {
        m_values[QStringLiteral("privacyPreset")] = detectPrivacyPreset(m_values);
        m_saveTimer->start();
    }
    // Existing installations created before the first-run setup screen should
    // not see it again after updating. Fresh profiles have no settings file yet.
    if (!disk.isEmpty() && disk.value(QStringLiteral("onboardingDone")).toBool()
        && !disk.contains(QStringLiteral("setupDone"))) {
        m_values[QStringLiteral("setupDone")] = true;
        m_saveTimer->start();
    }
    // Fixed DoH endpoints broke YouTube on ISPs where 1.1.1.1 or Quad9 is
    // unavailable. Default to Chromium's automatic secure DNS (system resolver
    // with DoH when reachable) and migrate old implicit defaults once. Explicit
    // Mullvad/custom choices are kept.
    if (!disk.contains(QStringLiteral("dohAutomaticMigrationDone"))) {
        const QString provider = m_values.value(QStringLiteral("dohProvider")).toString();
        if (disk.isEmpty() || provider.isEmpty() || provider == QLatin1String("cloudflare")
            || provider == QLatin1String("quad9")) {
            m_values[QStringLiteral("dohProvider")] = QStringLiteral("automatic");
            m_values[QStringLiteral("dohUrl")] = QString();
        }
        m_values[QStringLiteral("dohAutomaticMigrationDone")] = true;
        m_values[QStringLiteral("dohCloudflareMigrationDone")] = true;
        if (!disk.isEmpty()) m_saveTimer->start();
    }
    const QString se = m_values.value(QStringLiteral("searchEngine")).toString();
    if (se != QLatin1String("google") && se != QLatin1String("yandex")) {
        m_values[QStringLiteral("searchEngine")] = QStringLiteral("yandex");
    }
    m_values[QStringLiteral("proxyMode")] =
        normalizedProxyMode(m_values.value(QStringLiteral("proxyMode")).toString());
    const QString wall = m_values.value(QStringLiteral("newTabWallpaper")).toString();
    if (!disk.contains(QStringLiteral("newTabWallpaper")) && disk.contains(QStringLiteral("theme"))) {
        m_values[QStringLiteral("newTabWallpaper")] = Theme::wallpaperFor(m_values.value(QStringLiteral("theme")).toString());
    }
    static const QStringList wallpapers = {
        QStringLiteral("aurora"), QStringLiteral("mountains"), QStringLiteral("forest"),
        QStringLiteral("ocean"), QStringLiteral("city"), QStringLiteral("sakura"),
        QStringLiteral("desert"), QStringLiteral("meadow"),
        QStringLiteral("newyear-night"), QStringLiteral("winter-fairytale"),
        QStringLiteral("newyear-city"), QStringLiteral("newyear-lights"),
        QStringLiteral("sunset-glow"), QStringLiteral("cotton-candy"),
        QStringLiteral("midnight-glow"), QStringLiteral("emerald-mist"),
        QStringLiteral("peach-dawn"), QStringLiteral("berry-neon"),
        QStringLiteral("mint-breeze"), QStringLiteral("lavender-haze"),
        QStringLiteral("none"),
        QStringLiteral("custom"),
        QStringLiteral("live-aurora"), QStringLiteral("live-mountains"), QStringLiteral("live-forest"),
        QStringLiteral("live-ocean"), QStringLiteral("live-sakura"), QStringLiteral("live-desert"),
        QStringLiteral("live-meadow"), QStringLiteral("live-newyear"), QStringLiteral("live-wintertale"),
        QStringLiteral("live-newyearcity"), QStringLiteral("live-fireworks")
    };
    if (!wallpapers.contains(wall)) {
        m_values[QStringLiteral("newTabWallpaper")] = Theme::wallpaperFor(m_values.value(QStringLiteral("theme")).toString());
    }
    if (m_values.value(QStringLiteral("newTabWallpaper")).toString() == QLatin1String("custom")
        && m_values.value(QStringLiteral("customWallpaperPath")).toString().trimmed().isEmpty()) {
        m_values[QStringLiteral("newTabWallpaper")] = Theme::wallpaperFor(m_values.value(QStringLiteral("theme")).toString());
    }
}

bool Settings::hasConfiguredSystemProxy()
{
#ifdef Q_OS_WIN
    // Read the Windows Internet Settings without doing PAC/WPAD network
    // discovery on the startup thread or modifying the registry. Group policy
    // can specify per-machine rather than per-user settings.
    const QSettings policy(QStringLiteral("HKEY_LOCAL_MACHINE\\Software\\Policies\\Microsoft\\Windows\\CurrentVersion\\Internet Settings"), QSettings::NativeFormat);
    const bool machineWide = policy.value(QStringLiteral("ProxySettingsPerUser"), 1).toInt() == 0;
    const QSettings internet(machineWide
        ? QStringLiteral("HKEY_LOCAL_MACHINE\\Software\\Microsoft\\Windows\\CurrentVersion\\Internet Settings")
        : QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Internet Settings"), QSettings::NativeFormat);
    return (internet.value(QStringLiteral("ProxyEnable"), 0).toInt() != 0
            && !internet.value(QStringLiteral("ProxyServer")).toString().trimmed().isEmpty())
        || !internet.value(QStringLiteral("AutoConfigURL")).toString().trimmed().isEmpty();
#else
    return false;
#endif
}
QString Settings::normalizedProxyMode(const QString& mode)
{
    if (mode == QLatin1String("none") || mode == QLatin1String("system")
        || mode == QLatin1String("http") || mode == QLatin1String("socks5")) return mode;
    // A configured system proxy can be necessary for access on Windows. Do
    // not force direct mode on clean profiles in that case. Ordinary direct
    // profiles keep the old default and their extension PAC routing.
    return hasConfiguredSystemProxy() ? QStringLiteral("system") : QStringLiteral("none");
}
QVariantMap Settings::defaults()
{
    static const QVariantMap value=[] {
    QVariantMap m;
    // Appearance
    m[QStringLiteral("theme")] = QStringLiteral("abyss");
    m[QStringLiteral("uiFont")] = QStringLiteral("inter");
    m[QStringLiteral("language")] = I18n::systemLanguage();
    m[QStringLiteral("accent")] = QStringLiteral("#4A658E");
    m[QStringLiteral("panelOpacity")] = 68;
    m[QStringLiteral("blurEnabled")] = true;
    m[QStringLiteral("animations")] = true;
    m[QStringLiteral("compactMode")] = false;
    m[QStringLiteral("verticalTabs")] = false;
    m[QStringLiteral("verticalTabsWidth")] = 244;
    m[QStringLiteral("verticalTabsOpacity")] = 100;
    m[QStringLiteral("bookmarkUpdates")] = true;
    m[QStringLiteral("showBookmarksBar")] = true;
    m[QStringLiteral("showHomeButton")] = true;
    m[QStringLiteral("showFullUrl")] = false;
    m[QStringLiteral("typingAnimation")] = true;
    m[QStringLiteral("typingStyle")] = QStringLiteral("rise");
    m[QStringLiteral("typingSoundEnabled")] = true;
    m[QStringLiteral("typingSound")] = QStringLiteral("creamy");
    m[QStringLiteral("typingSoundVolume")] = 35;
    m[QStringLiteral("onboardingDone")] = false;
    m[QStringLiteral("setupDone")] = false;
    m[QStringLiteral("newTabCustomUrl")] = QString();
    m[QStringLiteral("newTabWallpaper")] = QStringLiteral("aurora");
    m[QStringLiteral("newTabWallpaperDim")] = 0;
    m[QStringLiteral("newTabWallpaperBlur")] = 0;
    m[QStringLiteral("newTabWidgetsEnabled")] = true;
    m[QStringLiteral("newTabWidgetStyle")] = QStringLiteral("deep");
    m[QStringLiteral("newTabWidgetsLayout")] = QString();
    m[QStringLiteral("newTabWidgetsHidden")] = QVariantList();
    m[QStringLiteral("customWallpaperPath")] = QString();
    m[QStringLiteral("homepage")] = QString();
    m[QStringLiteral("defaultZoom")] = 100;
    m[QStringLiteral("wheelSensitivity")] = 100;
    m[QStringLiteral("smoothScrolling")] = true;
    m[QStringLiteral("startupMode")] = QStringLiteral("newtab");
    m[QStringLiteral("sessionUrls")] = QVariantList();
    m[QStringLiteral("pinnedUrls")] = QVariantList();
    // Privacy
    m[QStringLiteral("privacyPreset")] = QStringLiteral("standard");
    m[QStringLiteral("passwordManagerEnabled")] = true;
    m[QStringLiteral("passwordAutofill")] = true;
    m[QStringLiteral("adblock")] = true;
    m[QStringLiteral("filterLists")] = true;
    m[QStringLiteral("blockThirdPartyCookies")] = true;
    m[QStringLiteral("blockThirdPartyRequests")] = false;
    m[QStringLiteral("stripTrackingParams")] = true;
    m[QStringLiteral("httpsOnly")] = true;
    m[QStringLiteral("antiFingerprint")] = true;
    m[QStringLiteral("disableWebRTC")] = true;
    m[QStringLiteral("trimReferrer")] = true;
    m[QStringLiteral("sendDNT")] = true;
    m[QStringLiteral("denyPermissions")] = true;
    m[QStringLiteral("blockPopups")] = false;
    m[QStringLiteral("disableHyperlinkAudit")] = true;
    m[QStringLiteral("dnsPrefetch")] = true;
    m[QStringLiteral("clearOnExit")] = false;
    m[QStringLiteral("customFilters")] = QString();
    // Network
    m[QStringLiteral("proxyMode")] = normalizedProxyMode(QString());
    m[QStringLiteral("proxyHost")] = QStringLiteral("127.0.0.1");
    m[QStringLiteral("proxyPort")] = 9050;
    m[QStringLiteral("dohEnabled")] = true;
    m[QStringLiteral("dohProvider")] = QStringLiteral("automatic");
    m[QStringLiteral("dohUrl")] = QString();
    m[QStringLiteral("dohCloudflareMigrationDone")] = true;
    m[QStringLiteral("dohAutomaticMigrationDone")] = true;
    m[QStringLiteral("customUserAgent")] = QString();
    // Search
    m[QStringLiteral("searchEngine")] = QStringLiteral("yandex");
    m[QStringLiteral("customSearchUrl")] = QString();
    // Downloads / counters
    m[QStringLiteral("downloadDir")] = QString();
    m[QStringLiteral("askDownloadDir")] = false;
    m[QStringLiteral("safeBrowsing")] = true;
    m[QStringLiteral("blockedTotal")] = 0;
    m[QStringLiteral("firefoxCookieImportDone")] = false;
    m[QStringLiteral("googleCaptchaCookiesRestored")] = false;
    m[QStringLiteral("googleEnidCleanupDone")] = false;
    m[QStringLiteral("autoUpdate")] = true;
    return m;
    }();
    return value;
}

QVariantMap Settings::peek()
{
    QVariantMap out;
    QFile f(settingsPath());
    if (!f.open(QIODevice::ReadOnly)) return out;
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) return out;
    return doc.object().toVariantMap();
}

bool Settings::requiresRestart(const QString& key)
{
    return restartKeySet().contains(key);
}

QStringList Settings::restartKeys()
{
    return restartKeySet().values();
}

namespace {
QString lowNvidiaVramMb()
{
    const QString sw = qEnvironmentVariable("DEEPTIZ_SOFTWARE_GPU").trimmed().toLower();
    if (sw == QLatin1String("1") || sw == QLatin1String("true") || sw == QLatin1String("yes") || sw == QLatin1String("on"))
        return QStringLiteral("forced");
    if (sw == QLatin1String("0") || sw == QLatin1String("false") || sw == QLatin1String("no") || sw == QLatin1String("off"))
        return {};
    const QString forceGpu = qEnvironmentVariable("DEEPTIZ_FORCE_GPU").trimmed().toLower();
    if (forceGpu == QLatin1String("1") || forceGpu == QLatin1String("true") || forceGpu == QLatin1String("yes") || forceGpu == QLatin1String("on"))
        return {};
#ifdef Q_OS_LINUX
    FILE* pipe = popen("timeout 0.6s nvidia-smi --query-gpu=memory.free --format=csv,noheader,nounits 2>/dev/null", "r");
    if (!pipe) return {};
    char buf[128];
    bool got = false;
    int minFree = -1;
    while (fgets(buf, sizeof(buf), pipe)) {
        bool ok = false;
        const int value = QString::fromLocal8Bit(buf).trimmed().toInt(&ok);
        if (ok && value >= 0 && (!got || value < minFree)) { got = true; minFree = value; }
    }
    pclose(pipe);
    if (got && minFree < 512) return QString::number(minFree);
#endif
    return {};
}
} // namespace

QStringList Settings::buildChromiumFlags(const QVariantMap& v)
{
    QStringList flags;
    flags << QStringLiteral("--disable-background-networking")
          << QStringLiteral("--disable-component-update")
          << QStringLiteral("--disable-domain-reliability")
          << QStringLiteral("--disable-sync")
          << QStringLiteral("--disable-breakpad")
          << QStringLiteral("--disable-crash-reporter")
          << QStringLiteral("--disable-metrics")
          << QStringLiteral("--disable-metrics-reporting")
          << QStringLiteral("--disable-client-side-phishing-detection")
          << QStringLiteral("--disable-default-apps")
          << QStringLiteral("--disable-component-extensions-with-background-pages")
          << QStringLiteral("--disable-field-trial-config")
          << QStringLiteral("--no-first-run")
          << QStringLiteral("--no-default-browser-check")
          << QStringLiteral("--disable-features=Translate,OptimizationHints,OptimizationHintsFetching,OptimizationGuideModelDownloading,OptimizationGuideOnDeviceModel,AutofillServerCommunication,InterestFeedContentSuggestions,MediaRouter,SpeculationRules,BackForwardCache,SpareRendererForSitePerProcess,NetworkTimeServiceQuerying")
          << QStringLiteral("--process-per-site")
          << QStringLiteral("--enable-quic")
          << QStringLiteral("--no-pings");
    // Плавную прокрутку колесика делаем сами в BrowserView (покадровая подача
    // дельты), поэтому встроенную анимацию Chromium отключаем во избежание
    // двойного сглаживания и запаздывания.
    flags << QStringLiteral("--disable-smooth-scrolling");

    // Снятие vsync-лимита 60 Гц у QtWebEngine: включено по умолчанию, чтобы
    // высокогерцовые дисплеи (120/144/165/240 Гц) и игры не упирались в 60 FPS
    // независимо от способа запуска. Отключить можно DEEPTIZ_LOCK_FPS=1.
    // --disable-frame-rate-limit здесь не используется: с ним YouTube после
    // перезагрузки страницы застревает на скелетоне и не гидрирует интерфейс.
    const QString lockFps = qEnvironmentVariable("DEEPTIZ_LOCK_FPS").trimmed().toLower();
    const bool lock60 = qEnvironmentVariableIsSet("DEEPTIZ_LOCK_FPS") && lockFps != QLatin1String("0")
        && lockFps != QLatin1String("false") && lockFps != QLatin1String("no") && lockFps != QLatin1String("off");
    if (!lock60) {
        flags << QStringLiteral("--disable-gpu-vsync");
    }

    const QString mode = normalizedProxyMode(v.value(QStringLiteral("proxyMode")).toString());
    const QString host = v.value(QStringLiteral("proxyHost")).toString().trimmed();
    const int port = v.value(QStringLiteral("proxyPort")).toInt();

    bool proxied = false;
    const bool useInternal = g_internalProxyPort > 0
        && mode != QLatin1String("socks5") && mode != QLatin1String("system");
    if (useInternal) {
        // Every request passes through our loopback proxy, which applies
        // extension proxy settings (PAC) at runtime without restarting.
        flags << QStringLiteral("--proxy-server=http://127.0.0.1:%1").arg(g_internalProxyPort);
        flags << QStringLiteral("--force-webrtc-ip-handling-policy=disable_non_proxied_udp");
        proxied = true;
    } else if (mode == QLatin1String("http")) {
        flags << QStringLiteral("--proxy-server=http://%1:%2").arg(host).arg(port);
        flags << QStringLiteral("--force-webrtc-ip-handling-policy=disable_non_proxied_udp");
        proxied = true;
    } else if (mode == QLatin1String("socks5")) {
        flags << QStringLiteral("--proxy-server=socks5://%1:%2").arg(host).arg(port);
        flags << QStringLiteral("--force-webrtc-ip-handling-policy=disable_non_proxied_udp");
        proxied = true;
    } else if (mode == QLatin1String("none")) {
        flags << QStringLiteral("--no-proxy-server");
    } else if (mode == QLatin1String("system") && hasConfiguredSystemProxy()) {
        // Keep DNS/WebRTC from bypassing the explicitly configured system
        // proxy. Chromium/Qt retain control over PAC/bypass rules and routing.
        flags << QStringLiteral("--force-webrtc-ip-handling-policy=disable_non_proxied_udp");
        proxied = true;
    }

    if (v.value(QStringLiteral("dohEnabled")).toBool() && !proxied) {
        const QString provider = v.value(QStringLiteral("dohProvider")).toString();
        if (provider == QLatin1String("automatic") || provider.isEmpty()) {
            // Chromium automatic mode tries secure DNS first and falls back to
            // the system resolver when DoH is blocked or unavailable. No fixed
            // template here, so one unreachable public resolver cannot break
            // YouTube or other sites out of the box.
            flags << QStringLiteral("--enable-features=DnsOverHttps,UseDnsHttpsSvcb")
                  << QStringLiteral("--dns-over-https-mode=automatic");
        } else {
            QString url;
            if (provider == QLatin1String("cloudflare")) url = QStringLiteral("https://1.1.1.1/dns-query");
            else if (provider == QLatin1String("mullvad")) url = QStringLiteral("https://dns.mullvad.net/dns-query");
            else if (provider == QLatin1String("custom")) url = v.value(QStringLiteral("dohUrl")).toString().trimmed();
            else url = QStringLiteral("https://dns.quad9.net/dns-query");
            if (!url.isEmpty()) {
                flags << QStringLiteral("--enable-features=DnsOverHttps,UseDnsHttpsSvcb")
                      << QStringLiteral("--dns-over-https-mode=automatic")
                      << QStringLiteral("--dns-over-https-templates=%1").arg(url);
            }
        }
    }
    if (!flags.contains(QStringLiteral("--enable-features=DnsOverHttps,UseDnsHttpsSvcb"))
        && v.value(QStringLiteral("dnsPrefetch")).toBool()) {
        // HTTPS/SVCB DNS-записи ускоряют установку соединения (ALPN, HTTP/3).
        flags << QStringLiteral("--enable-features=UseDnsHttpsSvcb");
    }

    // Мягкие лимиты памяти для слабых машин (2–8 ГБ ОЗУ). На системах с
    // большим объёмом памяти оставляем штатные лимиты Chromium/V8.
    const int tier = dt::memoryTier(dt::totalMemoryMb());
    // Do not cap V8's old-space size: modern heavy pages legitimately need more
    // than a few hundred MB and would crash the renderer (showing our error
    // page) on low-memory machines. Tab discarding handles memory pressure.
    if (tier >= 3) {
        flags << QStringLiteral("--renderer-process-limit=3");
    } else if (tier == 2) {
        flags << QStringLiteral("--renderer-process-limit=4");
    } else if (tier == 1) {
        flags << QStringLiteral("--renderer-process-limit=8");
    }
    const QString lowVram = lowNvidiaVramMb();
    if (!lowVram.isEmpty()) {
        flags << QStringLiteral("--disable-gpu");
        static bool warned = false;
        if (!warned) {
            warned = true;
            std::fprintf(stderr, "[DeepTiz] low GPU memory (%s MiB free) -> software rendering (--disable-gpu)\n", qPrintable(lowVram));
        }
    }
    return flags;
}

void Settings::applyChromiumFlags(const QVariantMap& values)
{
    const QStringList ours = buildChromiumFlags(values);
    QString existing = qEnvironmentVariable("QTWEBENGINE_CHROMIUM_FLAGS");
    QStringList safeExisting;
    for (const QString& p : existing.split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
        if (p == QLatin1String("--disable-web-security") || p.startsWith(QLatin1String("--disable-web-security=")))
            continue;
        safeExisting << p;
    }
    QStringList parts = safeExisting;
    for (const QString& f : ours) {
        const QString key = f.section(QLatin1Char('='), 0, 0);
        bool duplicate = false;
        for (const QString& p : safeExisting) {
            if (p == f || (p.startsWith(key + QLatin1Char('=')) && key != QLatin1String("--enable-features"))) {
                duplicate = true;
                break;
            }
        }
        if (!duplicate) parts << f;
    }
    qputenv("QTWEBENGINE_CHROMIUM_FLAGS", parts.join(QLatin1Char(' ')).toUtf8());
}

QVariant Settings::coerce(const QString& key, const QVariant& value) const
{
    const QVariant def = m_values.value(key);
    if (!def.isValid()) return value;
    switch (static_cast<QMetaType::Type>(def.typeId())) {
    case QMetaType::Bool:
        return value.toBool();
    case QMetaType::Int: {
        int n = value.toInt();
        if (key == QLatin1String("panelOpacity")) n = qBound(55, n, 100);
        if (key == QLatin1String("defaultZoom")) n = qBound(80, n, 150);
        if (key == QLatin1String("wheelSensitivity")) n = qBound(25, n, 300);
        if (key == QLatin1String("proxyPort")) n = qBound(1, n, 65535);
        if (key == QLatin1String("newTabWallpaperDim")) n = qBound(0, n, 85);
        if (key == QLatin1String("newTabWallpaperBlur")) n = qBound(0, n, 24);
        if (key == QLatin1String("verticalTabsWidth")) n = qBound(44, n, 460);
        if (key == QLatin1String("verticalTabsOpacity")) n = qBound(0, n, 100);
        if (key == QLatin1String("typingSoundVolume")) n = qBound(0, n, 100);
        if (key == QLatin1String("blockedTotal")) n = qMax(0, n);
        return n;
    }
    case QMetaType::QString: {
        const QString sv = value.toString();
        if (key == QLatin1String("proxyMode")) return normalizedProxyMode(sv);
        if (key == QLatin1String("privacyPreset")) {
            return isPrivacyPresetName(sv) ? sv : QStringLiteral("custom");
        }
        if (key == QLatin1String("uiFont")) return Fonts::normalizeId(sv);
        if (key == QLatin1String("language")) return I18n::isLanguage(sv) ? sv.trimmed().toLower() : QStringLiteral("en");
        if (key == QLatin1String("dohProvider")) {
            static const QStringList providers = { QStringLiteral("automatic"), QStringLiteral("cloudflare"),
                QStringLiteral("quad9"), QStringLiteral("mullvad"), QStringLiteral("custom") };
            return providers.contains(sv) ? sv : QStringLiteral("automatic");
        }
        if (key == QLatin1String("typingStyle")) {
            static const QStringList styles = { QStringLiteral("rise"), QStringLiteral("wave"),
                QStringLiteral("pop"), QStringLiteral("typewriter"), QStringLiteral("glow") };
            return styles.contains(sv) ? sv : QStringLiteral("rise");
        }
        if (key == QLatin1String("typingSound")) {
            static const QStringList sounds = { QStringLiteral("creamy"), QStringLiteral("mechanical"),
                QStringLiteral("typewriter"), QStringLiteral("pop"), QStringLiteral("wood") };
            return sounds.contains(sv) ? sv : QStringLiteral("creamy");
        }
        if (key == QLatin1String("newTabWidgetStyle")) {
            static const QStringList styles = { QStringLiteral("deep"), QStringLiteral("apple"), QStringLiteral("minimal"), QStringLiteral("minimalny") };
            return styles.contains(sv) ? sv : QStringLiteral("deep");
        }
        if (key == QLatin1String("newTabWidgetsLayout")) return sv.left(16384);
        if (key == QLatin1String("accent")) {
            static const QRegularExpression hexRe(QStringLiteral("^#[0-9a-fA-F]{6}$"));
            return hexRe.match(sv).hasMatch() ? sv : QStringLiteral("#4A658E");
        }
        if (key == QLatin1String("theme")) {
            static const QStringList themes = { QStringLiteral("abyss"), QStringLiteral("midnight"),
                QStringLiteral("slate"), QStringLiteral("ocean"), QStringLiteral("carbon") };
            return themes.contains(sv) ? sv : QStringLiteral("abyss");
        }
        if (key == QLatin1String("customFilters")) return sv.left(512 * 1024);
        if (key == QLatin1String("newTabCustomUrl") || key == QLatin1String("homepage")
            || key == QLatin1String("customWallpaperPath") || key == QLatin1String("downloadDir")
            || key == QLatin1String("customSearchUrl")) return sv.left(4096);
        if (key == QLatin1String("customUserAgent")) return sv.left(512);
        if (key == QLatin1String("dohUrl")) return sv.left(2048);
        if (key == QLatin1String("proxyHost")) return sv.left(255);
        return sv;
    }
    case QMetaType::QVariantList:
        return value.toList();
    case QMetaType::LongLong:
        return value.toLongLong();
    default:
        return value;
    }
}

QVariant Settings::get(const QString& key) const
{
    return m_values.value(key);
}

bool Settings::flag(const QString& key) const
{
    return m_values.value(key).toBool();
}

QString Settings::str(const QString& key) const
{
    return m_values.value(key).toString();
}

int Settings::num(const QString& key, int fallback) const
{
    const QVariant v = m_values.value(key);
    return v.isValid() ? v.toInt() : fallback;
}

QStringList Settings::list(const QString& key) const
{
    QStringList out;
    const QVariantList l = m_values.value(key).toList();
    for (const QVariant& v : l) out << v.toString();
    return out;
}

QVariantMap Settings::all() const
{
    return m_values;
}

void Settings::setValue(const QString& key, const QVariant& value)
{
    if (!m_values.contains(key)) return;
    const QVariant nv = coerce(key, value);
    if (m_values.value(key) == nv) return;
    m_values[key] = nv;

    if (privacyKeys().contains(key)) {
        const QString preset = detectPrivacyPreset(m_values);
        if (m_values.value(QStringLiteral("privacyPreset")).toString() != preset) {
            m_values[QStringLiteral("privacyPreset")] = preset;
            emit changed(QStringLiteral("privacyPreset"), preset);
        }
    }

    // Каждая тема имеет свои обои; свой файл пользователя не перезаписываем.
    const QString curWall = m_values.value(QStringLiteral("newTabWallpaper")).toString();
    if (key == QLatin1String("theme")
        && curWall != QLatin1String("custom") && !curWall.startsWith(QLatin1String("live-"))) {
        const QString paired = Theme::wallpaperFor(nv.toString());
        if (m_values.value(QStringLiteral("newTabWallpaper")).toString() != paired) {
            m_values[QStringLiteral("newTabWallpaper")] = paired;
            emit changed(QStringLiteral("newTabWallpaper"), paired);
        }
    }

    // Сначала уведомляем интерфейс, чтобы визуально всё менялось мгновенно,
    // затем сразу сохраняем настройку на диск.
    emit changed(key, nv);
    saveNow();
}

void Settings::applyPrivacyPreset(const QString& name)
{
    if (name != QLatin1String("standard") && name != QLatin1String("strict")
        && name != QLatin1String("maximum")) return;
    const QVariantMap def = defaults();
    QStringList keys = QStringList{ QStringLiteral("stripTrackingParams"), QStringLiteral("httpsOnly"),
        QStringLiteral("antiFingerprint"), QStringLiteral("disableWebRTC"), QStringLiteral("trimReferrer"),
        QStringLiteral("sendDNT"), QStringLiteral("denyPermissions"), QStringLiteral("blockPopups"),
        QStringLiteral("disableHyperlinkAudit"), QStringLiteral("dnsPrefetch"), QStringLiteral("clearOnExit"),
        QStringLiteral("blockThirdPartyRequests"), QStringLiteral("blockThirdPartyCookies"),
        QStringLiteral("adblock"), QStringLiteral("filterLists") };
    for (const QString& k : keys) {
        QVariant v = def.value(k);
        if (name == QLatin1String("strict") || name == QLatin1String("maximum")) {
            if (k == QLatin1String("trimReferrer") || k == QLatin1String("disableWebRTC") || k == QLatin1String("blockPopups")) v = true;
            if (k == QLatin1String("dnsPrefetch")) v = false;
        }
        if (name == QLatin1String("maximum")) {
            if (k == QLatin1String("blockThirdPartyRequests") || k == QLatin1String("clearOnExit")) v = true;
        }
        if (m_values.value(k) != v) {
            m_values[k] = v;
            emit changed(k, v);
        }
    }
    if (m_values.value(QStringLiteral("privacyPreset")).toString() != name) {
        m_values[QStringLiteral("privacyPreset")] = name;
        emit changed(QStringLiteral("privacyPreset"), name);
    }
    saveNow();
    emit bulkChanged();
}

void Settings::resetAll()
{
    const QVariantMap def = defaults();
    const QVariantMap old = m_values;
    for (auto it = def.constBegin(); it != def.constEnd(); ++it) {
        if (it.key() == QLatin1String("sessionUrls") || it.key() == QLatin1String("blockedTotal")
            || it.key() == QLatin1String("firefoxCookieImportDone")
            || it.key() == QLatin1String("googleCaptchaCookiesRestored")
            || it.key() == QLatin1String("googleEnidCleanupDone")
            || it.key() == QLatin1String("onboardingDone")
            || it.key() == QLatin1String("setupDone")
            || it.key() == QLatin1String("dohCloudflareMigrationDone")
            || it.key() == QLatin1String("dohAutomaticMigrationDone")) continue;
        m_values[it.key()] = it.value();
    }
    for (auto it = def.constBegin(); it != def.constEnd(); ++it) {
        if (old.value(it.key()) != m_values.value(it.key())) emit changed(it.key(), m_values.value(it.key()));
    }
    emit bulkChanged();
    saveNow();
}

void Settings::scheduleSave()
{
    if (m_saveTimer) m_saveTimer->start();
}

void Settings::saveNow()
{
    if (m_saveTimer) m_saveTimer->stop();
    QDir().mkpath(dt::configDir());
    QSaveFile f(settingsPath());
    if (!f.open(QIODevice::WriteOnly)) return;
    const QJsonDocument doc(QJsonObject::fromVariantMap(m_values));
    f.write(doc.toJson(QJsonDocument::Indented));
    f.commit();
}
