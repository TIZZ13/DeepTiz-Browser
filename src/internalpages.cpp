#include "internalpages.h"
#include "i18n.h"
#include "extensionmanager.h"

#include <QBuffer>
#include <QMimeDatabase>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QUrl>
#include <QWebEngineUrlRequestJob>

#include "internaldocument.h"

InternalSchemeHandler::InternalSchemeHandler(ExtensionManager* extensions, QObject* parent,
                                             std::function<QByteArray()> bootState)
    : QWebEngineUrlSchemeHandler(parent), m_extensions(extensions), m_bootState(std::move(bootState))
{
    QFile qwc(QStringLiteral(":/scripts/qwebchannel.js"));
    if (qwc.open(QIODevice::ReadOnly)) {
        m_qwebchannel = qwc.readAll();
    } else {
        qwc.setFileName(QStringLiteral(":/qtwebchannel/qwebchannel.js"));
        if (qwc.open(QIODevice::ReadOnly)) m_qwebchannel = qwc.readAll();
    }
}

QByteArray InternalSchemeHandler::page(const QString& host) const
{
    if (!dt::internalPageHosts().contains(host)) return QByteArray();
    auto finalize = [&](QByteArray out) {
        out.replace("__DT_LANG_PLACEHOLDER__", I18n::language().toUtf8());
        QByteArray boot;
        if (m_bootState) {
            const QByteArray stateJson = m_bootState();
            if (!stateJson.isEmpty()) {
                boot = "<script>window.__DT_BOOT_STATE=" + dt::jsonForInlineScript(stateJson) + ";</script>";
            }
        }
        out.replace("__DT_BOOT_SCRIPT__", boot);
        return out;
    };
    auto it = m_pages.constFind(host);
    if (it != m_pages.constEnd()) return finalize(it.value());

    QFile f(QStringLiteral(":/pages/%1.html").arg(host));
    if (!f.open(QIODevice::ReadOnly)) {
        m_pages.insert(host, QByteArray());
        return QByteArray();
    }
    QByteArray html = f.readAll();
    html.replace("//__QWEBCHANNEL__", m_qwebchannel);
    const QByteArray common = "<script src=\"/assets/common.js\"></script>";
    const QByteArray inject = "<script>window.__DT_LANG='__DT_LANG_PLACEHOLDER__';</script>"
                              "<script src=\"/assets/i18n-data.js\"></script>"
                              "<script src=\"/assets/i18n/__DT_LANG_PLACEHOLDER__.js\"></script>" + common;
    if (html.contains(common)) html.replace(common, inject);

    // Внутренние страницы получают единый CSP и запрет загрузки во фрейме.
    static const QByteArray guard =
        "<meta http-equiv=\"Content-Security-Policy\" content=\"default-src deeptiz:; "
        "script-src deeptiz: 'unsafe-inline'; style-src deeptiz: 'unsafe-inline'; "
        "img-src deeptiz: data:; font-src deeptiz:; connect-src deeptiz:; object-src 'none'; "
        "base-uri 'none'; form-action 'none'\">"
        "<script>if(window.top!==window.self){document.documentElement.innerHTML='';}</script>";
    const int head = html.indexOf("<head>");
    if (head >= 0) html.insert(head + 6, guard);
    else html.prepend(guard);
    const int guardPos = html.indexOf(guard);
    if (guardPos >= 0) html.insert(guardPos + guard.size(), "__DT_BOOT_SCRIPT__");
    else html.prepend("__DT_BOOT_SCRIPT__");

    m_pages.insert(host, html);
    return finalize(html);
}

QByteArray InternalSchemeHandler::asset(const QString& path, QByteArray* mime) const
{
    const auto cached = m_assetCache.constFind(path);
    if (cached != m_assetCache.constEnd()) {
        if (mime) *mime = m_assetCacheMimes.value(path);
        return cached.value();
    }
    // path starts with "/assets/"
    const QString a = path.mid(8);
    QString res;
    QByteArray m;
    if (a == QLatin1String("common.css")) { res = QStringLiteral(":/pages/common.css"); m = "text/css; charset=utf-8"; }
    else if (a == QLatin1String("windows-default-guide.js")) { res = QStringLiteral(":/pages/windows-default-guide.js"); m = "application/javascript; charset=utf-8"; }
    else if (a == QLatin1String("windows-default-guide.css")) { res = QStringLiteral(":/pages/windows-default-guide.css"); m = "text/css; charset=utf-8"; }
    else if (a == QLatin1String("common.js")) { res = QStringLiteral(":/pages/common.js"); m = "application/javascript; charset=utf-8"; }
    else if (a == QLatin1String("livewall.js")) { res = QStringLiteral(":/scripts/livewall.js"); m = "application/javascript; charset=utf-8"; }
    else if (a == QLatin1String("widgets.js")) { res = QStringLiteral(":/scripts/widgets.js"); m = "application/javascript; charset=utf-8"; }
    else if (a == QLatin1String("widgets.css")) { res = QStringLiteral(":/pages/widgets.css"); m = "text/css; charset=utf-8"; }
    else if (a == QLatin1String("i18n-data.js")) { res = QStringLiteral(":/scripts/i18n-data.js"); m = "application/javascript; charset=utf-8"; }
    else if (a.startsWith(QLatin1String("i18n/"))) {
        const QString fn = a.mid(5);
        static const QRegularExpression re(QStringLiteral("^[a-z]{2,3}\\.js$"));
        if (!re.match(fn).hasMatch()) return QByteArray();
        if (fn == QLatin1String("ru.js")) {
            // Russian is the source language of all internal pages; common.js
            // never uses the ru dictionary, so skip fetching/parsing 127 KB.
            if (mime) *mime = "application/javascript; charset=utf-8";
            return QByteArrayLiteral("/* Russian is the source language */");
        }
        res = QStringLiteral(":/scripts/i18n/%1").arg(fn);
        if (!QFileInfo::exists(res)) return QByteArray();
        m = "application/javascript; charset=utf-8";
    }
    else if (a.startsWith(QLatin1String("sites/"))) {
        const QString fn = a.mid(6);
        static const QStringList allowedSites = { QStringLiteral("google.png"), QStringLiteral("yandex.png"),
                                                  QStringLiteral("youtube.png"), QStringLiteral("github.png"),
                                                  QStringLiteral("wikipedia.png"), QStringLiteral("vk.png") };
        if (!allowedSites.contains(fn)) return QByteArray();
        res = QStringLiteral(":/sites/%1").arg(fn);
        m = "image/png";
    }
    else if (a == QLatin1String("logo-64.png")) { res = QStringLiteral(":/images/logo-64.png"); m = "image/png"; }
    else if (a == QLatin1String("logo.svg")) { res = QStringLiteral(":/images/logo.svg"); m = "image/svg+xml"; }
    else if (a.startsWith(QLatin1String("wallpapers/"))) {
        const QString fn = a.mid(11);
        static const QStringList walls = { QStringLiteral("aurora.svg"), QStringLiteral("mountains.svg"),
                                           QStringLiteral("forest.svg"), QStringLiteral("ocean.svg"),
                                           QStringLiteral("city.svg"), QStringLiteral("sakura.svg"),
                                           QStringLiteral("desert.svg"), QStringLiteral("meadow.svg"),
                                           QStringLiteral("newyear-night.svg"), QStringLiteral("winter-fairytale.svg"),
                                           QStringLiteral("newyear-city.svg"), QStringLiteral("newyear-lights.svg"),
                                           QStringLiteral("sunset-glow.svg"), QStringLiteral("cotton-candy.svg"),
                                           QStringLiteral("midnight-glow.svg"), QStringLiteral("emerald-mist.svg"),
                                           QStringLiteral("peach-dawn.svg"), QStringLiteral("berry-neon.svg"),
                                           QStringLiteral("mint-breeze.svg"), QStringLiteral("lavender-haze.svg"),
                                           QStringLiteral("art-live-aurora.svg"),
                                           QStringLiteral("art-live-ocean.svg"),
                                           QStringLiteral("art-live-sakura.svg"),
                                           QStringLiteral("art-live-desert.svg"),
                                           QStringLiteral("art-live-meadow.svg"),
                                           QStringLiteral("art-live-sakura-branch.svg") };
        static const QStringList previews = { QStringLiteral("preview-live-aurora.webp"),
            QStringLiteral("preview-live-ocean.webp"),
            QStringLiteral("preview-live-sakura.webp"),
            QStringLiteral("preview-live-desert.webp"),
            QStringLiteral("preview-live-meadow.webp") };
        if (!walls.contains(fn) && !previews.contains(fn)) return QByteArray();
        res = QStringLiteral(":/wallpapers/%1").arg(fn);
        m = previews.contains(fn) ? "image/webp" : "image/svg+xml";
    }
    else if (a.startsWith(QLatin1String("fonts/"))) {
        const QString fn = a.mid(6);
        if (fn.isEmpty() || fn.contains(QLatin1Char('/')) || fn.contains(QLatin1Char('\\'))
            || fn.contains(QStringLiteral(".."))) return QByteArray();
        res = QStringLiteral(":/fonts/%1").arg(fn);
        m = fn.endsWith(QLatin1String(".woff2")) ? "font/woff2" : "font/ttf";
        if (!QFileInfo::exists(res)) return QByteArray();
    } else {
        return QByteArray();
    }
    QFile f(res);
    if (!f.open(QIODevice::ReadOnly)) return QByteArray();
    const QByteArray data = f.readAll();
    if (mime) *mime = m;
    if (!data.isEmpty() && data.size() <= 2 * 1024 * 1024
        && m_assetCacheBytes + data.size() <= 12 * 1024 * 1024) {
        m_assetCache.insert(path, data);
        m_assetCacheMimes.insert(path, m);
        m_assetCacheBytes += data.size();
    }
    return data;
}

void InternalSchemeHandler::requestStarted(QWebEngineUrlRequestJob* job)
{
    if (!job) return;
    const QUrl url = job->requestUrl();
    const QString host = url.host().toLower();
    const QString path = url.path();

    if (m_extensions && host != QLatin1String("assets") && !dt::internalPageHosts().contains(host)) {
        auto serveExtension = [&](const QString& extId, const QString& rel) {
            if (rel == QLatin1String("__deeptiz_background__.html")) {
                const QString html = m_extensions->backgroundPageHtml(extId);
                if (!html.isEmpty()) {
                    auto* buf = new QBuffer(job);
                    buf->setData(html.toUtf8());
                    buf->open(QIODevice::ReadOnly);
                    job->reply(QByteArrayLiteral("text/html; charset=utf-8"), buf);
                    return;
                }
                job->fail(QWebEngineUrlRequestJob::UrlNotFound);
                return;
            }
            bool ok = false;
            const QString file = m_extensions->resolveResourcePath(extId, rel, &ok);
            if (!ok || file.isEmpty()) { job->fail(QWebEngineUrlRequestJob::UrlNotFound); return; }
            QFile f(file);
            if (!f.open(QIODevice::ReadOnly)) { job->fail(QWebEngineUrlRequestJob::UrlNotFound); return; }
            const QByteArray extData = f.read(20LL * 1024 * 1024 + 1);
            if (extData.size() > 20LL * 1024 * 1024) { job->fail(QWebEngineUrlRequestJob::UrlNotFound); return; }
            const QString lowerFile = file.toLower();
            QString mime;
            if (lowerFile.endsWith(QLatin1String(".html")) || lowerFile.endsWith(QLatin1String(".htm")))
                mime = QStringLiteral("text/html; charset=utf-8");
            else if (lowerFile.endsWith(QLatin1String(".js")) || lowerFile.endsWith(QLatin1String(".mjs")))
                mime = QStringLiteral("application/javascript; charset=utf-8");
            else if (lowerFile.endsWith(QLatin1String(".css")))
                mime = QStringLiteral("text/css; charset=utf-8");
            else if (lowerFile.endsWith(QLatin1String(".json")))
                mime = QStringLiteral("application/json; charset=utf-8");
            else
                mime = QMimeDatabase().mimeTypeForFileNameAndData(file, extData).name();
            auto* buf = new QBuffer(job);
            buf->setData(extData);
            buf->open(QIODevice::ReadOnly);
            job->reply(mime.toUtf8(), buf);
        };
        if (host == QLatin1String("ext")) {
            const QString p = path.startsWith(QLatin1Char('/')) ? path.mid(1) : path;
            QStringList parts = p.split(QLatin1Char('/'), Qt::KeepEmptyParts);
            if (parts.size() < 2) { job->fail(QWebEngineUrlRequestJob::UrlNotFound); return; }
            serveExtension(parts.takeFirst(), parts.join(QLatin1Char('/')));
            return;
        }
        QString rel = path.startsWith(QLatin1Char('/')) ? path.mid(1) : path;
        if (rel.isEmpty()) rel = QStringLiteral("index.html");
        serveExtension(host, rel);
        return;
    }
    if (!dt::mayReadBuiltInResource(job->initiator())) {
        job->fail(QWebEngineUrlRequestJob::RequestDenied);
        return;
    }
    if (!dt::internalPageHosts().contains(host)) {
        job->fail(QWebEngineUrlRequestJob::UrlNotFound);
        return;
    }

    QByteArray data;
    QByteArray mime = "text/html; charset=utf-8";

    if (host == QLatin1String("assets") || path.startsWith(QLatin1String("assets/"))) {
        // deeptiz://assets/... is not used; assets are loaded as deeptiz://<page>/assets/... by relative paths
    }

    if (path.startsWith(QLatin1String("/assets/"))) {
        data = asset(path, &mime);
        if (data.isEmpty()) {
            job->fail(QWebEngineUrlRequestJob::UrlNotFound);
            return;
        }
    } else if (path.isEmpty() || path == QLatin1String("/") || path == QLatin1String("/index.html")) {
        data = page(host);
        if (data.isEmpty()) {
            job->fail(QWebEngineUrlRequestJob::UrlNotFound);
            return;
        }
    } else {
        job->fail(QWebEngineUrlRequestJob::UrlNotFound);
        return;
    }

    auto* buf = new QBuffer(job);
    buf->setData(data);
    buf->open(QIODevice::ReadOnly);
    job->reply(mime, buf);
}
