#include "extensionruntime.h"

#include "appcore.h"
#include "extensionmanager.h"
#include "internalpages.h"
#include "localproxy.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSet>
#include <QUrl>
#include <QWebEnginePage>
#include <QWebEngineProfile>
#include <QWebEngineScript>
#include <QWebEngineScriptCollection>
#include <QWebEngineSettings>

#include <cstdio>

namespace {

QString jsStr(const QString& s)
{
    QJsonArray arr;
    arr.append(s);
    const QByteArray b = QJsonDocument(arr).toJson(QJsonDocument::Compact);
    if (b.size() >= 2) return QString::fromUtf8(b.mid(1, b.size() - 2));
    return QStringLiteral("\"\"");
}

QString jsValue(const QJsonValue& v)
{
    if (v.isNull() || v.isUndefined()) return QStringLiteral("null");
    if (v.isBool()) return v.toBool() ? QStringLiteral("true") : QStringLiteral("false");
    if (v.isDouble()) {
        const double d = v.toDouble();
        if (!qIsFinite(d)) return QStringLiteral("null");
        return QString::number(d, 'g', 17);
    }
    if (v.isString()) return jsStr(v.toString());
    QJsonDocument doc;
    if (v.isObject()) doc.setObject(v.toObject());
    else if (v.isArray()) doc.setArray(v.toArray());
    else return QStringLiteral("null");
    return QString::fromUtf8(doc.toJson(QJsonDocument::Compact));
}

void runtimeLog(const QString& msg)
{
    if (qEnvironmentVariableIsSet("DEEPTIZ_DEBUG"))
        std::fprintf(stderr, "[DeepTiz runtime] %s\n", qPrintable(msg));
}

class ExtensionRuntimePage : public QWebEnginePage
{
public:
    ExtensionRuntimePage(ExtensionRuntime* runtime, QWebEngineProfile* profile)
        : QWebEnginePage(profile, profile), m_runtime(runtime)
    {
    }

protected:
    void javaScriptConsoleMessage(JavaScriptConsoleMessageLevel level, const QString& message,
                                  int lineNumber, const QString& sourceID) override
    {
        Q_UNUSED(level);
        if (m_runtime && m_runtime->handleConsoleBridge(this, message)) return;
        if (qEnvironmentVariableIsSet("DEEPTIZ_DEBUG")) {
            std::fprintf(stderr, "[DeepTiz bg] console: %s (%s:%d)\n",
                         qPrintable(message), qPrintable(sourceID), lineNumber);
        }
    }

private:
    ExtensionRuntime* m_runtime = nullptr;
};

} // namespace

ExtensionRuntime::ExtensionRuntime(AppCore* core, QObject* parent)
    : QObject(parent), m_core(core)
{
}

ExtensionRuntime::~ExtensionRuntime()
{
    while (!m_backgrounds.isEmpty()) {
        Background b = m_backgrounds.takeLast();
        if (b.page) {
            unregisterPage(b.page);
            b.page->setParent(nullptr);
            b.page->deleteLater();
        }
        if (b.profile) b.profile->deleteLater();
    }
}

void ExtensionRuntime::initialize()
{
    if (m_initialized || !m_core || !m_core->extensions()) return;
    m_initialized = true;
    m_core->extensions()->ensureLoaded();
    connect(m_core->extensions(), &ExtensionManager::changed, this, &ExtensionRuntime::refreshBackgrounds,
            Qt::UniqueConnection);
    refreshBackgrounds();
}

void ExtensionRuntime::registerPage(const QString& extId, QWebEnginePage* page, bool background)
{
    if (!page || extId.isEmpty()) return;
    if (PageEntry* existing = entryFor(page)) {
        existing->extId = extId;
        existing->background = background;
        return;
    }
    PageEntry entry;
    entry.page = page;
    entry.extId = extId;
    entry.background = background;
    m_pages.append(entry);
    connect(page, &QObject::destroyed, this, [this, page]() { unregisterPage(page); });
}

void ExtensionRuntime::unregisterPage(QWebEnginePage* page)
{
    for (int i = m_pages.size() - 1; i >= 0; --i) {
        if (m_pages.at(i).page.data() == page || m_pages.at(i).page.isNull())
            m_pages.removeAt(i);
    }
    const QList<QString> keys = m_pending.keys();
    for (const QString& key : keys) {
        if (m_pending.value(key).sender.data() == page) m_pending.remove(key);
    }
    const QList<QString> fetchKeys = m_fetchReplies.keys();
    for (const QString& key : fetchKeys) {
        const FetchEntry e = m_fetchReplies.value(key);
        if (e.page.data() == page || e.page.isNull()) {
            m_fetchReplies.remove(key);
            if (e.reply) e.reply->abort();
        }
    }
}

ExtensionRuntime::PageEntry* ExtensionRuntime::entryFor(QWebEnginePage* page)
{
    for (PageEntry& e : m_pages) {
        if (e.page.data() == page) return &e;
    }
    return nullptr;
}

bool ExtensionRuntime::isBackgroundPage(QWebEnginePage* page) const
{
    for (const PageEntry& e : m_pages) {
        if (e.page.data() == page) return e.background;
    }
    return false;
}

bool ExtensionRuntime::handleConsoleBridge(QWebEnginePage* page, const QString& message)
{
    if (!m_core || !m_core->extensions()) return false;
    const QString token = m_core->extensions()->storageToken();
    if (token.isEmpty()) return false;

    auto extract = [&](const QString& prefix, QJsonObject* out) -> bool {
        if (!message.startsWith(prefix)) return false;
        const QString rest = message.mid(prefix.size());
        if (!rest.startsWith(token)) return true;
        QJsonParseError err{};
        const QJsonDocument doc = QJsonDocument::fromJson(rest.mid(token.size()).toUtf8(), &err);
        if (err.error == QJsonParseError::NoError && doc.isObject()) *out = doc.object();
        return true;
    };

    QJsonObject o;
    if (extract(QStringLiteral("__DT_EXT_STORAGE__"), &o)) {
        handleStorageMessage(page, o);
        return true;
    }
    if (extract(QStringLiteral("__DT_EXT_PROXY__"), &o)) {
        handleProxyMessage(page, o);
        return true;
    }
    if (extract(QStringLiteral("__DT_EXT_MSG__"), &o)) {
        handleRuntimeMessage(page, o);
        return true;
    }
    if (extract(QStringLiteral("__DT_EXT_REPLY__"), &o)) {
        handleRuntimeReply(page, o);
        return true;
    }
    if (extract(QStringLiteral("__DT_EXT_FETCH__"), &o)) {
        handleFetchMessage(page, o);
        return true;
    }
    if (extract(QStringLiteral("__DT_EXT_FETCH_ABORT__"), &o)) {
        handleFetchAbort(page, o);
        return true;
    }
    return false;
}

void ExtensionRuntime::handleStorageMessage(QWebEnginePage* source, const QJsonObject& o)
{
    const QString id = o.value(QStringLiteral("id")).toString();
    const QJsonObject data = o.value(QStringLiteral("data")).toObject();
    if (id.isEmpty() || !m_core || !m_core->extensions()) return;
    const QJsonObject oldStore = m_core->extensions()->storageFor(id);
    const bool accountChanged = oldStore.value(QStringLiteral("account")) != data.value(QStringLiteral("account"));
    m_core->extensions()->updateStorage(id, data);
    broadcastStorage(id, data, source);
    if (accountChanged) updateProxyCredentials(id);
}

void ExtensionRuntime::broadcastStorage(const QString& extId, const QJsonObject& storage, QWebEnginePage* except)
{
    const QString json = jsValue(QJsonValue(storage));
    for (const PageEntry& e : m_pages) {
        if (!e.page || e.page.data() == except || e.extId != extId) continue;
        sendJs(e.page.data(), QStringLiteral("window.__dtApplyStorage && window.__dtApplyStorage(%1);").arg(json));
    }
}

void ExtensionRuntime::handleProxyMessage(QWebEnginePage* source, const QJsonObject& o)
{
    const QString id = o.value(QStringLiteral("id")).toString();
    const QString action = o.value(QStringLiteral("action")).toString();
    const QString reqId = o.value(QStringLiteral("reqId")).toString();
    const QJsonObject creds = o.value(QStringLiteral("creds")).toObject();
    const QString user = creds.value(QStringLiteral("user")).toString();
    const QString pass = creds.value(QStringLiteral("pass")).toString();
    if (id.isEmpty()) return;

    if (action == QLatin1String("get")) {
        QJsonObject value = m_proxyValues.value(id);
        if (value.isEmpty()) value.insert(QStringLiteral("mode"), QStringLiteral("direct"));
        QJsonObject reply;
        reply.insert(QStringLiteral("value"), value);
        reply.insert(QStringLiteral("levelOfControl"), QStringLiteral("controlled_by_this_extension"));
        replyProxy(source, reqId, reply);
        return;
    }
    if (action == QLatin1String("set")) {
        const QJsonObject details = o.value(QStringLiteral("value")).toObject();
        const QJsonObject val = details.value(QStringLiteral("value")).toObject();
        const QString mode = val.value(QStringLiteral("mode")).toString();
        const QString pac = val.value(QStringLiteral("pacScript")).toObject()
                                .value(QStringLiteral("data")).toString();
        if (mode == QLatin1String("pac_script") && !pac.trimmed().isEmpty()) {
            m_proxyValues.insert(id, val);
            m_proxyPac.insert(id, pac);
            LocalProxy::instance().setPacScript(pac, user, pass);
            runtimeLog(QStringLiteral("proxy PAC applied ext=%1 bytes=%2 auth=%3")
                           .arg(id).arg(pac.size()).arg(user.isEmpty() ? 0 : 1));
        } else if (mode == QLatin1String("direct") || mode == QLatin1String("system")
                   || mode == QLatin1String("auto_detect") || mode.isEmpty()) {
            m_proxyValues.insert(id, val);
            m_proxyPac.remove(id);
            LocalProxy::instance().clearProxy();
            runtimeLog(QStringLiteral("proxy cleared ext=%1 mode=%2").arg(id, mode));
        }
        replyProxy(source, reqId, QJsonValue(QJsonValue::Null));
        return;
    }
    if (action == QLatin1String("clear")) {
        m_proxyValues.remove(id);
        m_proxyPac.remove(id);
        LocalProxy::instance().clearProxy();
        runtimeLog(QStringLiteral("proxy clear ext=%1").arg(id));
        replyProxy(source, reqId, QJsonValue(QJsonValue::Null));
    }
}

void ExtensionRuntime::replyProxy(QWebEnginePage* page, const QString& reqId, const QJsonValue& value)
{
    if (!page || reqId.isEmpty()) return;
    sendJs(page, QStringLiteral("window.__dtProxyReply && window.__dtProxyReply(%1, %2);")
                     .arg(jsStr(reqId), jsValue(value)));
}

QJsonObject ExtensionRuntime::proxyCredentials(const QString& extId) const
{
    QJsonObject out;
    if (!m_core || !m_core->extensions()) return out;
    const QJsonObject store = m_core->extensions()->storageFor(extId);
    const QJsonObject account = store.value(QStringLiteral("account")).toObject();
    if (account.value(QStringLiteral("type")).toString() == QLatin1String("logined")) {
        const QString email = account.value(QStringLiteral("email")).toString();
        const QJsonObject loginData = account.value(QStringLiteral("loginData")).toObject();
        const QJsonObject credentials = loginData.value(QStringLiteral("credentials")).toObject();
        const QString token = credentials.value(QStringLiteral("access_token")).toString();
        if (!email.isEmpty() && !token.isEmpty()) {
            out.insert(QStringLiteral("user"), email);
            out.insert(QStringLiteral("pass"), token);
        }
    }
    return out;
}

void ExtensionRuntime::updateProxyCredentials(const QString& extId)
{
    if (!m_proxyPac.contains(extId)) return;
    const QJsonObject creds = proxyCredentials(extId);
    LocalProxy::instance().setPacScript(m_proxyPac.value(extId),
                                        creds.value(QStringLiteral("user")).toString(),
                                        creds.value(QStringLiteral("pass")).toString());
    runtimeLog(QStringLiteral("proxy credentials updated ext=%1 auth=%2")
                   .arg(extId).arg(creds.contains(QStringLiteral("user")) ? 1 : 0));
}

QString ExtensionRuntime::pendingKey(QWebEnginePage* page, const QString& reqId) const
{
    return QString::number(reinterpret_cast<quintptr>(page), 16) + QLatin1Char(':') + reqId;
}

void ExtensionRuntime::handleRuntimeMessage(QWebEnginePage* source, const QJsonObject& o)
{
    const QString reqId = o.value(QStringLiteral("reqId")).toString();
    const QString id = o.value(QStringLiteral("id")).toString();
    const QJsonValue message = o.value(QStringLiteral("message"));
    if (reqId.isEmpty() || id.isEmpty()) return;

    PageEntry* senderEntry = entryFor(source);
    const bool senderIsBackground = senderEntry ? senderEntry->background : false;
    QList<QWebEnginePage*> targets;
    if (senderIsBackground) {
        for (const PageEntry& e : m_pages) {
            if (e.page && e.extId == id && e.page.data() != source && !e.background)
                targets.append(e.page.data());
        }
    } else {
        for (const Background& b : m_backgrounds) {
            if (b.page && b.extId == id) targets.append(b.page.data());
        }
    }
    if (targets.isEmpty()) {
        sendJs(source, QStringLiteral("window.__dtRuntimeReply && window.__dtRuntimeReply(%1, null);")
                         .arg(jsStr(reqId)));
        return;
    }
    QJsonObject senderObj;
    senderObj.insert(QStringLiteral("id"), id);
    senderObj.insert(QStringLiteral("url"), source ? source->url().toString() : QString());
    const QString senderJs = jsValue(senderObj);
    const QString msgJs = jsValue(message);
    for (QWebEnginePage* target : targets) {
        if (!target) continue;
        m_pending.insert(pendingKey(target, reqId), Pending{ source, reqId });
        sendJs(target, QStringLiteral("window.__dtRuntimeMessage && window.__dtRuntimeMessage(%1, %2, %3);")
                          .arg(jsStr(reqId), msgJs, senderJs));
    }
}

void ExtensionRuntime::handleRuntimeReply(QWebEnginePage* source, const QJsonObject& o)
{
    const QString reqId = o.value(QStringLiteral("reqId")).toString();
    if (reqId.isEmpty()) return;
    const QString key = pendingKey(source, reqId);
    auto it = m_pending.find(key);
    if (it == m_pending.end()) return;
    const Pending pending = it.value();
    m_pending.erase(it);
    QWebEnginePage* sender = pending.sender.data();
    if (!sender) return;
    const QJsonValue response = o.value(QStringLiteral("response"));
    sendJs(sender, QStringLiteral("window.__dtRuntimeReply && window.__dtRuntimeReply(%1, %2);")
                       .arg(jsStr(reqId), jsValue(response)));
}

void ExtensionRuntime::handleFetchMessage(QWebEnginePage* source, const QJsonObject& o)
{
    const QString reqId = o.value(QStringLiteral("reqId")).toString();
    const QString urlStr = o.value(QStringLiteral("url")).toString();
    const QString method = o.value(QStringLiteral("method")).toString().toUpper();
    if (reqId.isEmpty() || urlStr.isEmpty()) return;

    const QUrl url(urlStr);
    if (!url.isValid() || (url.scheme() != QLatin1String("http") && url.scheme() != QLatin1String("https"))) {
        QJsonObject result;
        result.insert(QStringLiteral("status"), 0);
        result.insert(QStringLiteral("ok"), false);
        result.insert(QStringLiteral("error"), QStringLiteral("Unsupported URL"));
        replyFetch(source, reqId, result);
        return;
    }
    if (!m_nam) m_nam = new QNetworkAccessManager(this);
    QNetworkRequest req(url);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  QStringLiteral("Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) "
                                 "Chrome/134.0.0.0 Safari/537.36 DeepTiz/1.0"));
    const QJsonObject headers = o.value(QStringLiteral("headers")).toObject();
    for (auto it = headers.constBegin(); it != headers.constEnd(); ++it) {
        const QString key = it.key().toLower();
        if (key == QLatin1String("content-length") || key == QLatin1String("host")
            || key == QLatin1String("connection") || key == QLatin1String("transfer-encoding")) {
            continue;
        }
        req.setRawHeader(it.key().toUtf8(), it.value().toString().toUtf8());
    }
    const QByteArray body = QByteArray::fromBase64(o.value(QStringLiteral("bodyBase64")).toString().toLatin1());
    const QString m = method.isEmpty() ? QStringLiteral("GET") : method;
    QNetworkReply* reply = nullptr;
    if (m == QLatin1String("GET") && body.isEmpty()) reply = m_nam->get(req);
    else if (m == QLatin1String("HEAD")) reply = m_nam->head(req);
    else if (m == QLatin1String("POST")) reply = m_nam->post(req, body);
    else if (m == QLatin1String("PUT")) reply = m_nam->put(req, body);
    else if (m == QLatin1String("DELETE") && body.isEmpty()) reply = m_nam->deleteResource(req);
    else reply = m_nam->sendCustomRequest(req, m.toUtf8(), body);
    if (!reply) return;

    const QString key = pendingKey(source, reqId);
    FetchEntry entry;
    entry.reply = reply;
    entry.page = source;
    entry.reqId = reqId;
    m_fetchReplies.insert(key, entry);
    connect(reply, &QNetworkReply::finished, this, [this, reply, key, pagePtr = QPointer<QWebEnginePage>(source), reqId, m, url]() {
        auto mapIt = m_fetchReplies.find(key);
        if (mapIt == m_fetchReplies.end()) {
            reply->deleteLater();
            return;
        }
        m_fetchReplies.erase(mapIt);
        QWebEnginePage* page = pagePtr.data();
        QJsonObject result;
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QString reason = reply->attribute(QNetworkRequest::HttpReasonPhraseAttribute).toString();
        const QByteArray data = reply->readAll();
        QJsonObject respHeaders;
        const auto rawHeaders = reply->rawHeaderPairs();
        for (const QNetworkReply::RawHeaderPair& pair : rawHeaders) {
            const QString k = QString::fromLatin1(pair.first).toLower();
            const QString v = QString::fromLatin1(pair.second);
            if (respHeaders.contains(k)) respHeaders.insert(k, respHeaders.value(k).toString() + QStringLiteral(", ") + v);
            else respHeaders.insert(k, v);
        }
        const bool hasHttp = status > 0;
        const QNetworkReply::NetworkError err = reply->error();
        const QString errText = reply->errorString();
        result.insert(QStringLiteral("status"), status);
        result.insert(QStringLiteral("statusText"), reason);
        result.insert(QStringLiteral("ok"), status >= 200 && status < 300);
        result.insert(QStringLiteral("url"), reply->url().toString());
        result.insert(QStringLiteral("headers"), respHeaders);
        result.insert(QStringLiteral("bodyBase64"), QString::fromLatin1(data.toBase64()));
        if (!hasHttp && err != QNetworkReply::NoError) result.insert(QStringLiteral("error"), errText);
        else result.insert(QStringLiteral("error"), QString());
        runtimeLog(QStringLiteral("fetch %1 %2 -> %3 (%4 bytes) ext")
                       .arg(m, url.toString()).arg(status).arg(data.size()));
        reply->deleteLater();
        if (page) replyFetch(page, reqId, result);
    });
}

void ExtensionRuntime::handleFetchAbort(QWebEnginePage* source, const QJsonObject& o)
{
    const QString reqId = o.value(QStringLiteral("reqId")).toString();
    if (reqId.isEmpty()) return;
    const QString key = pendingKey(source, reqId);
    auto it = m_fetchReplies.find(key);
    if (it == m_fetchReplies.end()) return;
    const FetchEntry e = it.value();
    m_fetchReplies.erase(it);
    if (e.reply) e.reply->abort();
}

void ExtensionRuntime::replyFetch(QWebEnginePage* page, const QString& reqId, const QJsonObject& result)
{
    if (!page || reqId.isEmpty()) return;
    sendJs(page, QStringLiteral("window.__dtFetchReply && window.__dtFetchReply(%1, %2);")
                     .arg(jsStr(reqId), jsValue(result)));
}

void ExtensionRuntime::sendJs(QWebEnginePage* page, const QString& js)
{
    if (!page || js.isEmpty()) return;
    page->runJavaScript(js);
}

void ExtensionRuntime::refreshBackgrounds()
{
    if (!m_core || !m_core->extensions()) return;
    QHash<QString, ExtensionInfo> want;
    for (const ExtensionInfo& info : m_core->extensions()->enabledExtensions()) {
        const QJsonObject bg = info.manifest.value(QStringLiteral("background")).toObject();
        if (bg.contains(QStringLiteral("service_worker")) || bg.contains(QStringLiteral("scripts"))
            || bg.contains(QStringLiteral("page"))) {
            want.insert(info.id, info);
        }
    }
    bool removed = true;
    while (removed) {
        removed = false;
        for (int i = 0; i < m_backgrounds.size(); ++i) {
            if (!want.contains(m_backgrounds.at(i).extId)) {
                stopBackground(m_backgrounds.at(i).extId);
                removed = true;
                break;
            }
        }
    }
    QSet<QString> have;
    for (const Background& b : m_backgrounds) have.insert(b.extId);
    for (auto it = want.constBegin(); it != want.constEnd(); ++it) {
        if (!have.contains(it.key())) startBackground(it.key());
    }
}

void ExtensionRuntime::startBackground(const QString& id)
{
    if (!m_core || !m_core->extensions() || id.isEmpty()) return;
    ExtensionInfo info;
    bool found = false;
    for (const ExtensionInfo& e : m_core->extensions()->enabledExtensions()) {
        if (e.id == id) { info = e; found = true; break; }
    }
    if (!found) return;
    const QJsonObject bg = info.manifest.value(QStringLiteral("background")).toObject();
    QString pagePath = QStringLiteral("__deeptiz_background__.html");
    const QString declaredPage = bg.value(QStringLiteral("page")).toString();
    if (!declaredPage.isEmpty()) {
        bool ok = false;
        if (!m_core->extensions()->resolveResourcePath(id, declaredPage, &ok).isEmpty()) pagePath = declaredPage;
    }
    if (pagePath == QLatin1String("__deeptiz_background__.html")
        && m_core->extensions()->backgroundPageHtml(id).isEmpty()) {
        return;
    }

    auto* profile = new QWebEngineProfile(this);
    profile->setSpellCheckEnabled(false);
    profile->setPushServiceEnabled(false);
    profile->setHttpCacheMaximumSize(16 * 1024 * 1024);
    profile->settings()->setAttribute(QWebEngineSettings::LocalContentCanAccessRemoteUrls, true);
    profile->settings()->setAttribute(QWebEngineSettings::LocalContentCanAccessFileUrls, true);
    profile->installUrlSchemeHandler(QByteArrayLiteral("deeptiz"),
                                     new InternalSchemeHandler(m_core->extensions(), profile));

    QWebEngineScript script;
    script.setName(QStringLiteral("DeepTizExtPageShim"));
    script.setSourceCode(m_core->extensions()->pageShimScript(id));
    script.setInjectionPoint(QWebEngineScript::DocumentCreation);
    script.setWorldId(QWebEngineScript::MainWorld);
    script.setRunsOnSubFrames(false);
    profile->scripts()->insert(script);

    auto* page = new ExtensionRuntimePage(this, profile);
    Background b;
    b.profile = profile;
    b.page = page;
    b.extId = id;
    m_backgrounds.append(b);
    registerPage(id, page, true);
    const QUrl url(QStringLiteral("deeptiz://%1/%2").arg(id, pagePath));
    runtimeLog(QStringLiteral("starting background for %1 at %2").arg(id, url.toString()));
    connect(page, &QWebEnginePage::loadFinished, this, [this, id, page](bool ok) {
        runtimeLog(QStringLiteral("background loadFinished ext=%1 ok=%2").arg(id).arg(ok ? 1 : 0));
        if (ok) {
            sendJs(page, QStringLiteral(
                "window.__dtDispatchLifecycle && (window.__dtDispatchLifecycle('onInstalled'), window.__dtDispatchLifecycle('onStartup'));"));
        }
    });
    page->load(url);
}

void ExtensionRuntime::stopBackground(const QString& id)
{
    for (int i = m_backgrounds.size() - 1; i >= 0; --i) {
        if (m_backgrounds.at(i).extId != id) continue;
        const Background b = m_backgrounds.takeAt(i);
        if (b.page) {
            unregisterPage(b.page.data());
            b.page->setParent(nullptr);
            b.page->deleteLater();
        }
        if (b.profile) b.profile->deleteLater();
    }
    if (m_proxyPac.contains(id) || m_proxyValues.contains(id)) {
        m_proxyPac.remove(id);
        m_proxyValues.remove(id);
        LocalProxy::instance().clearProxy();
    }
    runtimeLog(QStringLiteral("stopped background ext=%1").arg(id));
}
