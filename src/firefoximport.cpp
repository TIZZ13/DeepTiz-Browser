#include "firefoximport.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QNetworkCookie>
#include <QSet>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUrl>
#include <QVariant>
#include <QWebEngineCookieStore>
#include <QWebEngineProfile>

#include <cstdio>

namespace {

bool wantedHost(const QString& hostIn)
{
    QString h = hostIn.trimmed().toLower();
    if (h.startsWith(QLatin1Char('.'))) h = h.mid(1);
    if (h.isEmpty()) return false;
    auto inDomain = [&h](const char* domain) {
        const QString d = QString::fromLatin1(domain);
        return h == d || h.endsWith(QLatin1Char('.') + d);
    };
    return inDomain("google.com") || inDomain("google.ru") || inDomain("google.co.uk")
           || inDomain("google.de") || inDomain("google.kz") || inDomain("google.by")
           || inDomain("yandex.ru") || inDomain("yandex.com") || inDomain("yandex.net")
           || inDomain("yandexcloud.net") || inDomain("ya.ru") || inDomain("yandex.by")
           || inDomain("yandex.kz") || inDomain("gstatic.com");
}

bool isGoogleAccountDomain(const QString& hostIn)
{
    QString h = hostIn.trimmed().toLower();
    if (h.startsWith(QLatin1Char('.'))) h = h.mid(1);
    if (h.isEmpty()) return false;
    auto suffix = [&h](const char* d) {
        const QString s = QString::fromLatin1(d);
        return h == s || h.endsWith(QLatin1Char('.') + s);
    };
    return suffix("google.com") || suffix("google.ru") || suffix("google.co.uk")
           || suffix("google.de") || suffix("google.kz") || suffix("google.by")
           || suffix("youtube.com") || suffix("youtu.be") || suffix("gstatic.com")
           || suffix("googleusercontent.com") || suffix("ggpht.com") || suffix("ytimg.com")
           || suffix("googlevideo.com");
}

// Полный перенос cookies Google/YouTube из Firefox нужен, чтобы поиск с этого IP
// не получал капчу. Конфликт со входом решается автоматически: при
// accounts.google.com/CookieMismatch браузер удаляет только авторизационные
// cookies Google и перезагружает страницу входа.
QString findFirefoxCookies()
{
    QStringList roots;
    const QString home = QDir::homePath();
    roots << home + QStringLiteral("/.config/mozilla/firefox")
          << home + QStringLiteral("/.mozilla/firefox")
          << home + QStringLiteral("/.var/app/org.mozilla.firefox/.mozilla/firefox")
          << home + QStringLiteral("/.var/app/org.mozilla.firefox/.config/mozilla/firefox");
#if defined(Q_OS_WIN)
    const QString appData = qEnvironmentVariable("APPDATA");
    const QString localData = qEnvironmentVariable("LOCALAPPDATA");
    if (!appData.isEmpty()) roots << appData + QStringLiteral("/Mozilla/Firefox");
    if (!localData.isEmpty()) roots << localData + QStringLiteral("/Mozilla/Firefox");
#endif
    QString best;
    qint64 bestTime = 0;
    for (const QString& root : roots) {
        if (!QDir(root).exists()) continue;
        QDirIterator it(root, { QStringLiteral("cookies.sqlite") }, QDir::Files,
                        QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString path = it.next();
            const QFileInfo fi(path);
            if (fi.size() < 1024) continue;
            const qint64 t = fi.lastModified().toMSecsSinceEpoch();
            if (t > bestTime) {
                bestTime = t;
                best = path;
            }
        }
    }
    return best;
}

} // namespace

FirefoxImport::Result FirefoxImport::importSearchCookies(QWebEngineProfile* profile)
{
    Result result;
    if (!profile) return result;
    const QString src = findFirefoxCookies();
    if (src.isEmpty()) return result;
    result.source = src;

    QTemporaryDir temp(QDir::tempPath() + QStringLiteral("/deeptiz-ffimport-XXXXXX"));
    if (!temp.isValid()) return result;
    const QString baseName = QStringLiteral("cookies.sqlite");
    const QString dst = temp.filePath(baseName);
    if (!QFile::copy(src, dst)) return result;
    for (const QString& suffix : { QStringLiteral("-wal"), QStringLiteral("-shm") }) {
        const QString s = src + suffix;
        if (QFileInfo::exists(s)) QFile::copy(s, dst + suffix);
    }

    const QString connName = QStringLiteral("dt_firefox_import");
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connName);
        db.setConnectOptions(QStringLiteral("QSQLITE_BUSY_TIMEOUT=1500"));
        db.setDatabaseName(dst);
        if (!db.open()) {
            QSqlDatabase::removeDatabase(connName);
            return result;
        }

        QSqlQuery q(db);
        const bool ok = q.exec(QStringLiteral(
            "SELECT host, name, value, path, expiry, isSecure, isHttpOnly, sameSite, originAttributes "
            "FROM moz_cookies WHERE host LIKE '%google%' OR host LIKE '%yandex%' OR host LIKE '%ya.ru%' "
            "OR host LIKE '%gstatic%'"));
        if (ok) {
            QWebEngineCookieStore* store = profile->cookieStore();
            const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
            while (q.next()) {
                const QString host = q.value(0).toString().trimmed().toLower();
                const QString name = q.value(1).toString();
                const QString value = q.value(2).toString();
                const QString path = q.value(3).toString().isEmpty() ? QStringLiteral("/") : q.value(3).toString();
                const qint64 expiry = q.value(4).toLongLong();
                const bool secure = q.value(5).toInt() != 0;
                const bool httpOnly = q.value(6).toInt() != 0;
                const int sameSite = q.value(7).toInt();
                const QString originAttrs = q.value(8).toString();

                if (!wantedHost(host) || name.isEmpty()) { ++result.skipped; continue; }
                // __Secure-ENID из Firefox в связке с остальными cookies Google
                // заставляет поиск показывать капчу; Google выдаст свежий сам.
                if (name == QLatin1String("__Secure-ENID") || name == QLatin1String("ENID")) {
                    ++result.skipped;
                    continue;
                }
                if (originAttrs.contains(QLatin1String("partitionKey"))
                    || originAttrs.contains(QLatin1String("userContextId"))
                    || originAttrs.contains(QLatin1String("firstPartyDomain"))) {
                    ++result.skipped;
                    continue;
                }
                if (expiry > 0 && expiry < nowMs) { ++result.skipped; continue; }

                QNetworkCookie cookie(name.toUtf8(), value.toUtf8());
                QString cleanHost = host;
                if (cleanHost.startsWith(QLatin1Char('.'))) cleanHost = cleanHost.mid(1);
                cookie.setDomain(host.startsWith(QLatin1Char('.')) ? host : cleanHost);
                cookie.setPath(path);
                cookie.setSecure(secure);
                cookie.setHttpOnly(httpOnly);
                if (expiry > 0) cookie.setExpirationDate(QDateTime::fromMSecsSinceEpoch(expiry, Qt::UTC));
                if (sameSite == 2) cookie.setSameSitePolicy(QNetworkCookie::SameSite::Strict);
                else if (sameSite == 1) cookie.setSameSitePolicy(QNetworkCookie::SameSite::Lax);
                else if (secure) cookie.setSameSitePolicy(QNetworkCookie::SameSite::None);
                else cookie.setSameSitePolicy(QNetworkCookie::SameSite::Default);

                const QUrl origin(QStringLiteral("https://") + cleanHost + QLatin1Char('/'));
                store->setCookie(cookie, origin);
                ++result.imported;
            }
        }
        db.close();
    }
    QSqlDatabase::removeDatabase(connName);
    if (qEnvironmentVariableIsSet("DEEPTIZ_DEBUG")) {
        std::fprintf(stderr, "[DeepTiz] Firefox cookies import: imported=%d skipped=%d source=%s\n",
                     result.imported, result.skipped, qPrintable(result.source));
    }
    return result;
}
