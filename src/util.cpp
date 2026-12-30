#include "util.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QHostAddress>
#if defined(Q_OS_WIN)
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#else
#  include <QFile>
#endif
#include <QLocale>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QUrlQuery>
#include "i18n.h"

namespace dt {

QString configDir()
{
#if defined(Q_OS_WIN)
    static const QString dir = []() {
        QString base = qEnvironmentVariable("APPDATA");
        if (base.isEmpty()) base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        if (base.isEmpty()) base = QDir::homePath();
        return QDir(base).filePath(QStringLiteral("DeepTiz Browser"));
    }();
    return dir;
#else
    static const QString dir = QDir::homePath() + QStringLiteral("/.config/deeptiz-browser");
    return dir;
#endif
}

QString dataDir()
{
#if defined(Q_OS_WIN)
    static const QString dir = []() {
        QString base = qEnvironmentVariable("LOCALAPPDATA");
        if (base.isEmpty()) base = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
        if (base.isEmpty()) base = QDir::homePath();
        return QDir(base).filePath(QStringLiteral("DeepTiz Browser"));
    }();
    return dir;
#else
    static const QString dir = QDir::homePath() + QStringLiteral("/.local/share/deeptiz-browser");
    return dir;
#endif
}

QString defaultChromeUa(const QString& chromeFullVersion)
{
#if defined(Q_OS_WIN)
    const QString platform = QStringLiteral("Windows NT 10.0; Win64; x64");
#elif defined(Q_OS_MACOS)
    const QString platform = QStringLiteral("Macintosh; Intel Mac OS X 10_15_7");
#else
    const QString platform = QStringLiteral("X11; Linux x86_64");
#endif
    return QStringLiteral("Mozilla/5.0 (%1) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/%2 Safari/537.36")
        .arg(platform, chromeFullVersion);
}

QString filtersDir()
{
    return dataDir() + QStringLiteral("/filters");
}

#if defined(Q_OS_WIN)
static void readMemoryMb(qint64& totalMb, qint64& availMb)
{
    MEMORYSTATUSEX st;
    ZeroMemory(&st, sizeof(st));
    st.dwLength = sizeof(st);
    if (GlobalMemoryStatusEx(&st)) {
        totalMb = qint64(st.ullTotalPhys / (1024ULL * 1024ULL));
        availMb = qint64(st.ullAvailPhys / (1024ULL * 1024ULL));
    } else {
        totalMb = 0;
        availMb = 0;
    }
}
#else
static void readMemoryMb(qint64& totalMb, qint64& availMb)
{
    totalMb = 0;
    availMb = 0;
    QFile f(QStringLiteral("/proc/meminfo"));
    if (!f.open(QIODevice::ReadOnly)) return;
    qint64 totalKb = 0, availKb = 0, freeKb = 0, buffersKb = 0, cachedKb = 0;
    const QByteArray data = f.readAll();
    for (const QByteArray& raw : data.split('\n')) {
        const QByteArray line = raw.trimmed();
        const int sep = line.indexOf(':');
        if (sep <= 0) continue;
        const QByteArray key = line.left(sep);
        bool ok = false;
        const qint64 kb = line.mid(sep + 1).trimmed().split(' ').value(0).toLongLong(&ok);
        if (!ok) continue;
        if (key == "MemTotal") totalKb = kb;
        else if (key == "MemAvailable") availKb = kb;
        else if (key == "MemFree") freeKb = kb;
        else if (key == "Buffers") buffersKb = kb;
        else if (key == "Cached") cachedKb = kb;
    }
    if (availKb <= 0) availKb = freeKb + buffersKb + cachedKb;
    totalMb = totalKb / 1024;
    availMb = availKb / 1024;
}
#endif

qint64 totalMemoryMb()
{
    qint64 totalMb = 0, availMb = 0;
    readMemoryMb(totalMb, availMb);
    return totalMb;
}

qint64 availableMemoryMb()
{
    qint64 totalMb = 0, availMb = 0;
    readMemoryMb(totalMb, availMb);
    return availMb;
}

int memoryTier(qint64 totalMb)
{
    if (totalMb <= 0) return 0;
    if (totalMb <= 2560) return 3;
    if (totalMb <= 4096) return 2;
    if (totalMb <= 8192) return 1;
    return 0;
}

QString prettyUrl(const QString& urlString, bool showFull)
{
    return prettyUrl(QUrl(urlString), showFull);
}

QString prettyUrl(const QUrl& url, bool showFull)
{
    const QString scheme = url.scheme().toLower();
    if (scheme == QLatin1String("deeptiz")) {
        const QString host = url.host().toLower();
        if (host == QLatin1String("newtab")) return I18n::t(QStringLiteral("Новая вкладка"));
        if (host == QLatin1String("settings")) return I18n::t(QStringLiteral("Настройки"));
        if (host == QLatin1String("history")) return I18n::t(QStringLiteral("История"));
        if (host == QLatin1String("bookmarks")) return I18n::t(QStringLiteral("Закладки"));
        if (host == QLatin1String("downloads")) return I18n::t(QStringLiteral("Загрузки"));
        if (host == QLatin1String("error")) return I18n::t(QStringLiteral("Ошибка загрузки"));
        return url.toString();
    }
    if (scheme == QLatin1String("about")) {
        if (url.path() == QLatin1String("blank") || url.path().isEmpty()) return I18n::t(QStringLiteral("Новая вкладка"));
        return url.toString();
    }
    if (scheme != QLatin1String("http") && scheme != QLatin1String("https"))
        return url.toString();
    if (showFull) {
        QString s = url.toEncoded(QUrl::RemovePassword | QUrl::RemoveFragment);
        return s;
    }
    QString s = url.toString(QUrl::RemoveScheme | QUrl::RemovePassword | QUrl::RemoveFragment);
    if (s.startsWith(QLatin1String("//"))) s.remove(0, 2);
    if (s.startsWith(QLatin1String("www."), Qt::CaseInsensitive)) s.remove(0, 4);
    if (s.endsWith(QLatin1Char('/')) && s.count(QLatin1Char('/')) == 1) s.chop(1);
    if (s.isEmpty()) return url.toString();
    return s;
}

static const QSet<QString> kTrackingKeys = {
    QStringLiteral("fbclid"), QStringLiteral("gclid"), QStringLiteral("dclid"),
    QStringLiteral("gbraid"), QStringLiteral("wbraid"), QStringLiteral("msclkid"),
    QStringLiteral("yclid"), QStringLiteral("mc_eid"), QStringLiteral("mc_cid"),
    QStringLiteral("igshid"), QStringLiteral("twclid"), QStringLiteral("ttclid"),
    QStringLiteral("li_fat_id"), QStringLiteral("_hsenc"), QStringLiteral("_hsmi"),
    QStringLiteral("vero_id"), QStringLiteral("s_cid")
};

static bool isTrackingKey(const QString& key)
{
    const QString k = key.toLower();
    return k.startsWith(QLatin1String("utm_")) || kTrackingKeys.contains(k);
}

bool hasTrackingParams(const QUrl& url)
{
    const QUrlQuery q(url);
    const auto items = q.queryItems(QUrl::FullyDecoded);
    for (const auto& it : items) {
        if (isTrackingKey(it.first)) return true;
    }
    return false;
}

QUrl stripTrackingParams(const QUrl& url, bool* changed)
{
    if (changed) *changed = false;
    if (!url.hasQuery()) return url;
    // Only decode the key for classification. Rebuilding the remaining pairs
    // from FullyDecoded items corrupts nested URLs, signatures and OAuth state:
    // e.g. %252F becomes %2F and %2B becomes a literal plus.
    const QStringList items = url.query(QUrl::FullyEncoded).split(QLatin1Char('&'), Qt::KeepEmptyParts);
    QStringList kept;
    kept.reserve(items.size());
    for (const QString& item : items) {
        const qsizetype equals = item.indexOf(QLatin1Char('='));
        const QString key = QUrl::fromPercentEncoding(item.left(equals < 0 ? item.size() : equals).toLatin1());
        if (!isTrackingKey(key)) kept.append(item);
    }
    if (kept.size() == items.size()) return url;
    QUrl res = url;
    res.setQuery(kept.isEmpty() ? QString() : kept.join(QLatin1Char('&')), QUrl::StrictMode);
    if (changed) *changed = true;
    return res;
}

static const QSet<QString>& ccSlds()
{
    static const QSet<QString> s = {
        QStringLiteral("co.uk"), QStringLiteral("org.uk"), QStringLiteral("ac.uk"), QStringLiteral("gov.uk"),
        QStringLiteral("me.uk"), QStringLiteral("net.uk"), QStringLiteral("com.au"), QStringLiteral("net.au"),
        QStringLiteral("org.au"), QStringLiteral("edu.au"), QStringLiteral("gov.au"), QStringLiteral("co.jp"),
        QStringLiteral("ne.jp"), QStringLiteral("or.jp"), QStringLiteral("ac.jp"), QStringLiteral("go.jp"),
        QStringLiteral("com.br"), QStringLiteral("net.br"), QStringLiteral("org.br"), QStringLiteral("gov.br"),
        QStringLiteral("com.cn"), QStringLiteral("net.cn"), QStringLiteral("org.cn"), QStringLiteral("gov.cn"),
        QStringLiteral("com.tr"), QStringLiteral("com.kr"), QStringLiteral("co.kr"), QStringLiteral("or.kr"),
        QStringLiteral("co.nz"), QStringLiteral("net.nz"), QStringLiteral("org.nz"), QStringLiteral("co.za"),
        QStringLiteral("org.za"), QStringLiteral("com.mx"), QStringLiteral("com.ar"), QStringLiteral("com.ua"),
        QStringLiteral("com.by"), QStringLiteral("com.kz"), QStringLiteral("com.ru"), QStringLiteral("net.ru"),
        QStringLiteral("org.ru"), QStringLiteral("com.pl"), QStringLiteral("net.pl"), QStringLiteral("com.es"),
        QStringLiteral("com.fr"), QStringLiteral("com.de"), QStringLiteral("com.it"), QStringLiteral("com.nl"),
        QStringLiteral("com.se"), QStringLiteral("com.tw"), QStringLiteral("com.hk"), QStringLiteral("com.sg"),
        QStringLiteral("com.my"), QStringLiteral("co.id"), QStringLiteral("co.in"), QStringLiteral("net.in"),
        QStringLiteral("org.in"), QStringLiteral("co.il"), QStringLiteral("co.th"), QStringLiteral("com.vn"),
        QStringLiteral("com.ph"), QStringLiteral("com.pk"), QStringLiteral("com.eg"), QStringLiteral("com.sa"),
        QStringLiteral("com.ng"), QStringLiteral("co.ke"), QStringLiteral("github.io"), QStringLiteral("gitlab.io")
    };
    return s;
}

bool isIpHost(const QString& host)
{
    const QString h = host.trimmed();
    if (h.isEmpty()) return false;
    QHostAddress addr;
    if (addr.setAddress(h)) return true;
    static const QRegularExpression ipv4(QStringLiteral("^\\d{1,3}(\\.\\d{1,3}){3}$"));
    return ipv4.match(h).hasMatch();
}

QString baseDomain(const QString& hostIn)
{
    QString host = hostIn.trimmed().toLower();
    if (host.endsWith(QLatin1Char('.'))) host.chop(1);
    if (host.isEmpty() || isIpHost(host)) return host;
    const QStringList parts = host.split(QLatin1Char('.'), Qt::SkipEmptyParts);
    if (parts.size() <= 2) return host;
    const QString lastTwo = parts.at(parts.size() - 2) + QLatin1Char('.') + parts.at(parts.size() - 1);
    if (ccSlds().contains(lastTwo)) {
        if (parts.size() >= 3) return parts.at(parts.size() - 3) + QLatin1Char('.') + lastTwo;
        return lastTwo;
    }
    return lastTwo;
}

bool isLocalHost(const QString& hostIn)
{
    const QString h = hostIn.trimmed().toLower();
    if (h == QLatin1String("localhost") || h.endsWith(QLatin1String(".localhost"))) return true;
    if (h == QLatin1String("127.0.0.1") || h == QLatin1String("::1") || h == QLatin1String("[::1]")) return true;
    if (h.startsWith(QLatin1String("127."))) return true;
    return false;
}

bool isLocalPageOrigin(const QUrl& origin)
{
    const QString scheme = origin.scheme().toLower();
    if (scheme == QLatin1String("file") || scheme == QLatin1String("deeptiz")) return true;
    return isLocalHost(origin.host());
}

bool sameSite(const QUrl& a, const QUrl& b)
{
    const QString ha = a.host().toLower();
    const QString hb = b.host().toLower();
    if (ha.isEmpty() || hb.isEmpty()) return ha == hb;
    return baseDomain(ha) == baseDomain(hb);
}

QString formatBytes(qint64 bytes)
{
    if (bytes < 0) return QStringLiteral("—");
    const QLocale ru(QLocale::Russian, QLocale::Russia);
    if (bytes < 1024) return I18n::t(QStringLiteral("%1 Б")).arg(bytes);
    double kb = bytes / 1024.0;
    if (kb < 1024) return I18n::t(QStringLiteral("%1 КБ")).arg(ru.toString(kb, 'f', kb < 10 ? 1 : 0));
    double mb = kb / 1024.0;
    if (mb < 1024) return I18n::t(QStringLiteral("%1 МБ")).arg(ru.toString(mb, 'f', mb < 10 ? 1 : 0));
    double gb = mb / 1024.0;
    return I18n::t(QStringLiteral("%1 ГБ")).arg(ru.toString(gb, 'f', 2));
}

QString nowIso()
{
    return QDateTime::currentDateTime().toString(Qt::ISODate);
}

QString hostOf(const QUrl& url)
{
    return url.host().toLower();
}

bool isCaptchaOrChallengeUrl(const QUrl& url)
{
    if (!url.isValid()) return false;
    const QString h = url.host().toLower();
    const QString p = url.path().toLower();
    static const QRegularExpression hostRe(QStringLiteral(
        "captcha|recaptcha|hcaptcha|turnstile|arkose|funcaptcha|geetest|challenge-platform|challenges\\.cloudflare\\.com|yandexcloud\\.net"));
    static const QRegularExpression pathRe(QStringLiteral(
        "captcha|recaptcha|hcaptcha|turnstile|arkose|funcaptcha|geetest|challenge-platform|/cdn-cgi/challenge-platform|/sorry(/|$)"));
    return hostRe.match(h).hasMatch() || pathRe.match(p).hasMatch();
}

bool isWebUrl(const QUrl& url)
{
    const QString s = url.scheme().toLower();
    return s == QLatin1String("http") || s == QLatin1String("https");
}

QString sanitizeFileName(const QString& name)
{
    QString n = name;
    n.replace(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|\\x00-\\x1f]")), QStringLiteral("_"));
    n = n.trimmed();
    if (n.isEmpty()) n = QStringLiteral("download");
    return n;
}

QString uniquePath(const QString& dir, const QString& fileName)
{
    const QString clean = sanitizeFileName(fileName);
    QFileInfo fi(clean);
    const QString base = fi.completeBaseName();
    const QString suffix = fi.suffix();
    QString candidate = QDir(dir).filePath(clean);
    int n = 1;
    while (QFileInfo::exists(candidate)) {
        const QString name = suffix.isEmpty() ? QStringLiteral("%1 (%2)").arg(base).arg(n)
                                              : QStringLiteral("%1 (%2).%3").arg(base).arg(n).arg(suffix);
        candidate = QDir(dir).filePath(name);
        ++n;
    }
    return candidate;
}

} // namespace dt
