#include "extensionpolicy.h"
#include "internaldocument.h"
#include "aiweblifetime.h"
#include "extensionruntime.h"

#include "appcore.h"
#include "browserwindow.h"
#include "browsertab.h"
#include "extensionmanager.h"
#include "internalpages.h"
#include "localproxy.h"
#include "util.h"

#include <QApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSet>
#include <QTimer>
#include <QUrl>
#include <QVariant>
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

QString jsArray(const QJsonArray& arr)
{
    return QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact));
}

QString jsObject(const QJsonObject& obj)
{
    return QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact));
}

bool globMatch(const QString& pattern, const QString& text)
{
    if (pattern.isEmpty()) return true;
    QString rx;
    rx.reserve(pattern.size() * 2);
    for (const QChar c : pattern) {
        if (c == QLatin1Char('*')) rx += QStringLiteral(".*");
        else if (c == QLatin1Char('?')) rx += QLatin1Char('.');
        else rx += QRegularExpression::escape(QString(c));
    }
    QRegularExpression re(QStringLiteral("^") + rx + QStringLiteral("$"),
                          QRegularExpression::CaseInsensitiveOption);
    return re.match(text).hasMatch();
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
    QPointer<ExtensionRuntime> m_runtime;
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
        }
        dt::retireAiWebContext(b.page, b.profile);
    }
}

void ExtensionRuntime::initialize()
{
    if (m_initialized || !m_core || !m_core->extensions()) return;
    m_initialized = true;
    m_core->extensions()->ensureLoaded();
    connect(m_core->extensions(), &ExtensionManager::changed, this, &ExtensionRuntime::refreshBackgrounds,
            Qt::UniqueConnection);
    if (!m_eventTimer) {
        m_eventTimer = new QTimer(this);
        m_eventTimer->setObjectName(QStringLiteral("dtExtensionEvents"));
        m_eventTimer->setInterval(400);
        connect(m_eventTimer, &QTimer::timeout, this, &ExtensionRuntime::pollEvents);
    }
    refreshBackgrounds();
}

void ExtensionRuntime::registerPage(const QString& extId, QWebEnginePage* page, bool background,BrowserTab* gestureTab)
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
    if (!background && gestureTab && !gestureTab->isPrivate() && dt::ordinaryWebPage(gestureTab->url())) {
        entry.gestureTab=gestureTab; entry.gestureUrl=gestureTab->url();
    }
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
    const QList<QString> contentKeys = m_contentPending.keys();
    for (const QString& key : contentKeys) {
        if (m_contentPending.value(key).sender.data() == page) m_contentPending.remove(key);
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
    if (PageEntry* entry = entryFor(page)) {
        if (!dt::isOwnExtensionDocument(page->url(), entry->extId)
            || !m_core->extensions()->isEnabled(entry->extId)) return false;
    }
    if (!entryFor(page)) {
        auto* tab = tabForPage(page);
        if (!tab || !dt::ordinaryWebPage(page->url())) return false;
    }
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
    if (extract(QStringLiteral("__DT_EXT_CONTENT_REPLY__"), &o)) {
        handleContentReply(page, o);
        return true;
    }
    if (extract(QStringLiteral("__DT_EXT_API__"), &o)) {
        handleApiMessage(page, o);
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
    const QString id = messageExtId(source, o.value(QStringLiteral("id")).toString());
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
    const QString id = messageExtId(source, o.value(QStringLiteral("id")).toString());
    const QString action = o.value(QStringLiteral("action")).toString();
    const QString reqId = o.value(QStringLiteral("reqId")).toString();
    const QJsonObject creds = o.value(QStringLiteral("creds")).toObject();
    const QString user = creds.value(QStringLiteral("user")).toString();
    const QString pass = creds.value(QStringLiteral("pass")).toString();
    if (id.isEmpty()) return;

    if (!m_core || !m_core->extensions() || !dt::extensionHasPermission(m_core->extensions()->manifestFor(id),QStringLiteral("proxy"))) return;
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

QString ExtensionRuntime::messageExtId(QWebEnginePage* source, const QString& claimed) const
{
    if (claimed.isEmpty() || !m_core || !m_core->extensions() || !m_core->extensions()->isEnabled(claimed)) return {};
    if (PageEntry* entry = const_cast<ExtensionRuntime*>(this)->entryFor(source)) {
        // Registered extension pages may only act for the extension that owns them.
        if (entry->extId != claimed) return {};
    }
    return claimed;
}

void ExtensionRuntime::handleRuntimeMessage(QWebEnginePage* source, const QJsonObject& o)
{
    const QString reqId = o.value(QStringLiteral("reqId")).toString();
    const QString id = messageExtId(source, o.value(QStringLiteral("id")).toString());
    const QJsonValue message = o.value(QStringLiteral("message"));
    if (reqId.isEmpty() || id.isEmpty()) return;

    PageEntry* senderEntry = entryFor(source);
    const bool senderIsBackground = senderEntry ? senderEntry->background : false;
    const bool fromContent = (senderEntry == nullptr);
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
        if (fromContent) {
            sendJsInWorld(source, QStringLiteral("window.__dtContentRuntimeReply && window.__dtContentRuntimeReply(%1, null);")
                                      .arg(jsStr(reqId)), QWebEngineScript::ApplicationWorld);
        } else {
            sendJs(source, QStringLiteral("window.__dtRuntimeReply && window.__dtRuntimeReply(%1, null);")
                               .arg(jsStr(reqId)));
        }
        return;
    }
    QJsonObject senderObj;
    senderObj.insert(QStringLiteral("id"), id);
    senderObj.insert(QStringLiteral("url"), source ? source->url().toString() : QString());
    if (fromContent) {
        if (BrowserTab* tab = tabForPage(source)) {
            senderObj.insert(QStringLiteral("tab"), tabObject(tab,id));
            senderObj.insert(QStringLiteral("frameId"), 0);
        }
    }
    const QString senderJs = jsObject(senderObj);
    const QString msgJs = jsValue(message);
    for (QWebEnginePage* target : targets) {
        if (!target) continue;
        m_pending.insert(pendingKey(target, reqId), Pending{ source, reqId, fromContent });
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
    if (pending.contentWorld) {
        sendJsInWorld(sender, QStringLiteral("window.__dtContentRuntimeReply && window.__dtContentRuntimeReply(%1, %2);")
                                  .arg(jsStr(reqId), jsValue(response)), QWebEngineScript::ApplicationWorld);
    } else {
        sendJs(sender, QStringLiteral("window.__dtRuntimeReply && window.__dtRuntimeReply(%1, %2);")
                           .arg(jsStr(reqId), jsValue(response)));
    }
}

void ExtensionRuntime::handleContentReply(QWebEnginePage* source, const QJsonObject& o)
{
    const QString deliveryId = o.value(QStringLiteral("reqId")).toString();
    if (deliveryId.isEmpty()) return;
    const QString key = pendingKey(source, deliveryId);
    auto it = m_contentPending.find(key);
    if (it == m_contentPending.end()) return;
    const ContentPending pending = it.value();
    m_contentPending.erase(it);
    QWebEnginePage* sender = pending.sender.data();
    if (!sender) return;
    replyApi(sender, pending.reqId, o.value(QStringLiteral("response")));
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
    PageEntry* owner=entryFor(source);
    if (!owner || !m_core || !m_core->extensions()->isEnabled(owner->extId)) return;
    const QString ownerId=owner->extId;
    if (!dt::extensionHasHost(m_core->extensions()->manifestFor(ownerId),url) || !url.userInfo().isEmpty()) {
        QJsonObject result{{QStringLiteral("status"),0},{QStringLiteral("ok"),false},
                           {QStringLiteral("error"),QStringLiteral("Extension lacks host permission")}};
        replyFetch(source,reqId,result); return;
    }
    auto*& network=m_networks[owner->extId];
    if (!network) network=new QNetworkAccessManager(this);
    QNetworkRequest req(url);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::UserVerifiedRedirectPolicy);
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  dt::defaultChromeUa(QStringLiteral("140.0.0.0")) + QStringLiteral(" DeepTiz/1.0"));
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
    if (m == QLatin1String("GET") && body.isEmpty()) reply = network->get(req);
    else if (m == QLatin1String("HEAD")) reply = network->head(req);
    else if (m == QLatin1String("POST")) reply = network->post(req, body);
    else if (m == QLatin1String("PUT")) reply = network->put(req, body);
    else if (m == QLatin1String("DELETE") && body.isEmpty()) reply = network->deleteResource(req);
    else reply = network->sendCustomRequest(req, m.toUtf8(), body);
    if (!reply) return;
    connect(reply,&QNetworkReply::redirected,reply,[this,reply,ownerId](const QUrl& next){
        const QUrl u=reply->url().resolved(next);
        if ((reply->url().scheme()!=QLatin1String("https") || u.scheme()==QLatin1String("https"))
            && u.userInfo().isEmpty() && m_core && m_core->extensions()
            && dt::extensionHasHost(m_core->extensions()->manifestFor(ownerId),u)) emit reply->redirectAllowed();
        else reply->abort();
    });
    // The existing custom bridge serializes the full response; constrain that
    // memory use rather than allowing an unlimited native buffer.
    constexpr qint64 maxResponse=64LL*1024*1024;
    reply->setReadBufferSize(maxResponse+1);
    connect(reply,&QIODevice::readyRead,reply,[reply]{
        if(reply->bytesAvailable()>maxResponse) reply->abort();
    });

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
        const QByteArray data = reply->bytesAvailable()<=64LL*1024*1024?reply->readAll():QByteArray{};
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
    const PageEntry* entry = entryFor(page);
    if (!entry || !dt::isOwnExtensionDocument(page->url(), entry->extId)
        || !m_core || !m_core->extensions() || !m_core->extensions()->isEnabled(entry->extId)) return;
    // The queued script must recheck the document in case navigation completes
    // between the native URL check and script execution.
    const QString guarded = QStringLiteral("if (location.protocol === 'deeptiz:' && location.hostname === %1 && (!location.port || location.port === '443')) {\n")
                            .arg(jsStr(entry->extId)) + js + QStringLiteral("\n}");
    page->runJavaScript(guarded);
}

void ExtensionRuntime::sendJsInWorld(QWebEnginePage* page, const QString& js, quint32 worldId)
{
    if (!page || js.isEmpty()) return;
    page->runJavaScript(js, worldId);
}

void ExtensionRuntime::replyApi(QWebEnginePage* page, const QString& reqId, const QJsonValue& result,
                                const QString& error)
{
    if (!page || reqId.isEmpty()) return;
    const QString errJs = error.isEmpty() ? QStringLiteral("null") : jsStr(error);
    sendJs(page, QStringLiteral("window.__dtApiReply && window.__dtApiReply(%1, %2, %3);")
                     .arg(jsStr(reqId), jsValue(result), errJs));
}

qint64 ExtensionRuntime::tabId(BrowserTab* tab)
{
    if (!tab) return -1;
    const auto it = m_tabIds.constFind(tab);
    if (it != m_tabIds.cend()) return it.value();
    const qint64 id = m_nextTabId++;
    m_tabIds.insert(tab, id);
    connect(tab, &QObject::destroyed, this, [this, tab]() { m_tabIds.remove(tab); });
    return id;
}

qint64 ExtensionRuntime::windowId(BrowserWindow* window)
{
    if (!window) return -1;
    const auto it = m_windowIds.constFind(window);
    if (it != m_windowIds.cend()) return it.value();
    const qint64 id = m_nextWindowId++;
    m_windowIds.insert(window, id);
    connect(window, &QObject::destroyed, this, [this, window]() {
        m_windowIds.remove(window);
        if (m_lastFocusedWindow.data() == window) m_lastFocusedWindow.clear();
    });
    return id;
}

BrowserTab* ExtensionRuntime::findTab(qint64 id) const
{
    if (!m_core) return nullptr;
    for (BrowserWindow* w : m_core->windows()) {
        if (!w || w->isPrivate()) continue;
        for (BrowserTab* t : w->tabs()) {
            if (t && const_cast<ExtensionRuntime*>(this)->tabId(t) == id) return t;
        }
    }
    return nullptr;
}

BrowserWindow* ExtensionRuntime::findWindow(qint64 id) const
{
    if (!m_core) return nullptr;
    for (BrowserWindow* w : m_core->windows()) {
        if (w && !w->isPrivate() && const_cast<ExtensionRuntime*>(this)->windowId(w) == id) return w;
    }
    return nullptr;
}

BrowserWindow* ExtensionRuntime::focusedWindow() const
{
    if (!m_core) return nullptr;
    const auto& wins = m_core->windows();
    if (QWidget* aw = QApplication::activeWindow()) {
        if (auto* bw = qobject_cast<BrowserWindow*>(aw)) {
            if (!bw->isPrivate() && wins.contains(bw)) {
                m_lastFocusedWindow = bw;
                return bw;
            }
        }
    }
    for (BrowserWindow* w : wins) {
        if (w && !w->isPrivate() && w->isActiveWindow()) {
            m_lastFocusedWindow = w;
            return w;
        }
    }
    if (m_lastFocusedWindow && !m_lastFocusedWindow->isPrivate() && wins.contains(m_lastFocusedWindow.data()))
        return m_lastFocusedWindow.data();
    for (auto i=wins.crbegin();i!=wins.crend();++i) if (*i && !(*i)->isPrivate()) return *i;
    return nullptr;
}

BrowserTab* ExtensionRuntime::tabForPage(QWebEnginePage* page) const
{
    if (!page || !m_core) return nullptr;
    for (BrowserWindow* w : m_core->windows()) {
        if (!w || w->isPrivate()) continue;
        for (BrowserTab* t : w->tabs()) {
            if (t && t->page() == page) return t;
        }
    }
    return nullptr;
}

QJsonObject ExtensionRuntime::tabObject(BrowserTab* tab, const QString& extId) const
{
    QJsonObject o;
    if (!tab || tab->isPrivate()) return o;
    ExtensionRuntime* self = const_cast<ExtensionRuntime*>(this);
    BrowserWindow* w = tab->browserWindow();
    const bool active = w && w->currentTab() == tab;
    o.insert(QStringLiteral("id"), double(self->tabId(tab)));
    o.insert(QStringLiteral("windowId"), double(w ? self->windowId(w) : -1));
    o.insert(QStringLiteral("index"), w ? w->tabs().indexOf(tab) : 0);
    o.insert(QStringLiteral("active"), active);
    o.insert(QStringLiteral("highlighted"), active);
    o.insert(QStringLiteral("pinned"), w && w->isTabPinned(tab));
    o.insert(QStringLiteral("url"), tab->urlString());
    o.insert(QStringLiteral("pendingUrl"), tab->urlString());
    o.insert(QStringLiteral("title"), tab->displayTitle());
    o.insert(QStringLiteral("status"), tab->isLoading() ? QStringLiteral("loading") : QStringLiteral("complete"));
    o.insert(QStringLiteral("incognito"), tab->isPrivate());
    o.insert(QStringLiteral("discarded"), tab->isDiscarded());
    o.insert(QStringLiteral("autoDiscardable"), true);
    o.insert(QStringLiteral("groupId"), -1);
    o.insert(QStringLiteral("width"), tab->view() ? tab->view()->width() : 0);
    o.insert(QStringLiteral("height"), tab->view() ? tab->view()->height() : 0);
    o.insert(QStringLiteral("audible"), false);
    o.insert(QStringLiteral("frozen"), false);
    return extId.isEmpty() ? o : redactTab(o,extId);
}

QJsonObject ExtensionRuntime::windowObject(BrowserWindow* window, bool withTabs, const QString& extId) const
{
    QJsonObject o;
    if (!window || window->isPrivate()) return o;
    ExtensionRuntime* self = const_cast<ExtensionRuntime*>(this);
    o.insert(QStringLiteral("id"), double(self->windowId(window)));
    o.insert(QStringLiteral("focused"), focusedWindow() == window);
    QString state = QStringLiteral("normal");
    if (window->isMinimized()) state = QStringLiteral("minimized");
    else if (window->isFullScreen()) state = QStringLiteral("fullscreen");
    else if (window->isMaximized()) state = QStringLiteral("maximized");
    o.insert(QStringLiteral("state"), state);
    o.insert(QStringLiteral("type"), QStringLiteral("normal"));
    o.insert(QStringLiteral("incognito"), window->isPrivate());
    o.insert(QStringLiteral("alwaysOnTop"), bool(window->windowFlags() & Qt::WindowStaysOnTopHint));
    o.insert(QStringLiteral("top"), window->pos().y());
    o.insert(QStringLiteral("left"), window->pos().x());
    o.insert(QStringLiteral("width"), window->width());
    o.insert(QStringLiteral("height"), window->height());
    if (withTabs) {
        QJsonArray tabs;
        for (BrowserTab* t : window->tabs()) {
            if (t) tabs.append(tabObject(t,extId));
        }
        o.insert(QStringLiteral("tabs"), tabs);
    }
    return o;
}

QList<BrowserTab*> ExtensionRuntime::allTabs() const
{
    QList<BrowserTab*> out;
    if (!m_core) return out;
    for (BrowserWindow* w : m_core->windows()) {
        if (!w || w->isPrivate()) continue;
        for (BrowserTab* t : w->tabs()) {
            if (t) out.append(t);
        }
    }
    return out;
}

QString ExtensionRuntime::resolveScriptFiles(const QString& extId, const QJsonArray& files, QString* error) const
{
    if (error) error->clear();
    if (!m_core || !m_core->extensions()) {
        if (error) *error = QStringLiteral("Extension manager is unavailable");
        return {};
    }
    QString out;
    for (const QJsonValue& v : files) {
        QString rel = v.toString();
        while (rel.startsWith(QLatin1Char('/'))) rel.remove(0, 1);
        if (rel.isEmpty()) continue;
        bool ok = false;
        const QString path = m_core->extensions()->resolveResourcePath(extId, rel, &ok);
        if (!ok || path.isEmpty()) {
            if (error) *error = QStringLiteral("Could not load file: ") + v.toString();
            return {};
        }
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) {
            if (error) *error = QStringLiteral("Could not read file: ") + v.toString();
            return {};
        }
        out += QString::fromUtf8(f.readAll());
        out += QStringLiteral("\n;\n");
    }
    return out;
}

void ExtensionRuntime::handleApiMessage(QWebEnginePage* source, const QJsonObject& o)
{
    const QString reqId = o.value(QStringLiteral("reqId")).toString();
    if (reqId.isEmpty()) return;
    PageEntry* entry = entryFor(source);
    if (!entry) {
        replyApi(source, reqId, QJsonValue::Null, QStringLiteral("Extension context is not registered"));
        return;
    }
    const QString action = o.value(QStringLiteral("action")).toString();
    const QJsonObject params = o.value(QStringLiteral("params")).toObject();
    handleApiAction(source, entry->extId, reqId, action, params);
}

void ExtensionRuntime::handleApiAction(QWebEnginePage* source, const QString& extId, const QString& reqId,
                                       const QString& action, const QJsonObject& params)
{
    if (action.startsWith(QLatin1String("tabs."))) {
        handleTabsAction(source, extId, reqId, action.mid(5), params);
    } else if (action.startsWith(QLatin1String("windows."))) {
        handleWindowsAction(source, extId, reqId, action.mid(8), params);
    } else if (action.startsWith(QLatin1String("scripting."))) {
        handleScriptingAction(source, extId, reqId, action.mid(10), params);
    } else {
        replyApi(source, reqId, QJsonValue::Null, QStringLiteral("API method is not implemented: ") + action);
    }
}

void ExtensionRuntime::handleTabsAction(QWebEnginePage* source, const QString& extId, const QString& reqId,
                                        const QString& action, const QJsonObject& params)
{
    auto idFrom = [](const QJsonValue& v) -> qint64 {
        if (v.isString()) return v.toString().toLongLong();
        if (v.isDouble()) return qint64(v.toDouble());
        return -1;
    };
    auto activeTab = [this]() -> BrowserTab* {
        BrowserWindow* w = focusedWindow();
        return w ? w->currentTab() : nullptr;
    };
    auto fail = [this, source, reqId](const QString& msg) {
        replyApi(source, reqId, QJsonValue::Null, msg);
    };

    if (action == QLatin1String("query")) {
        BrowserWindow* fw = focusedWindow();
        const qint64 currentWid = fw ? windowId(fw) : -1;
        qint64 targetWid = -1;
        if (params.contains(QStringLiteral("windowId")))
            targetWid = idFrom(params.value(QStringLiteral("windowId")));
        if (params.value(QStringLiteral("currentWindow")).toBool()
            || params.value(QStringLiteral("lastFocusedWindow")).toBool())
            targetWid = currentWid;
        if (targetWid == -2) targetWid = currentWid;
        const bool hasActive = params.contains(QStringLiteral("active"));
        const bool wantActive = params.value(QStringLiteral("active")).toBool();
        const bool hasIncognito = params.contains(QStringLiteral("incognito"));
        const bool wantIncognito = params.value(QStringLiteral("incognito")).toBool();
        const bool hasPinned = params.contains(QStringLiteral("pinned"));
        const bool wantPinned = params.value(QStringLiteral("pinned")).toBool();
        const bool hasDiscarded = params.contains(QStringLiteral("discarded"));
        const bool wantDiscarded = params.value(QStringLiteral("discarded")).toBool();
        const QString wantStatus = params.value(QStringLiteral("status")).toString();
        QJsonArray urlFilters;
        if (params.value(QStringLiteral("url")).isArray())
            urlFilters = params.value(QStringLiteral("url")).toArray();
        else if (params.value(QStringLiteral("url")).isString())
            urlFilters.append(params.value(QStringLiteral("url")).toString());
        QJsonArray titleFilters;
        if (params.value(QStringLiteral("title")).isArray())
            titleFilters = params.value(QStringLiteral("title")).toArray();
        else if (params.value(QStringLiteral("title")).isString())
            titleFilters.append(params.value(QStringLiteral("title")).toString());

        QJsonArray out;
        for (BrowserTab* t : allTabs()) {
            BrowserWindow* w = t->browserWindow();
            if (!w) continue;
            const qint64 wid = windowId(w);
            if (targetWid >= 0 && wid != targetWid) continue;
            const bool active = w->currentTab() == t;
            if (hasActive && active != wantActive) continue;
            if (hasIncognito && t->isPrivate() != wantIncognito) continue;
            if (hasPinned && w->isTabPinned(t) != wantPinned) continue;
            if (hasDiscarded && t->isDiscarded() != wantDiscarded) continue;
            if (!wantStatus.isEmpty()) {
                const QString st = t->isLoading() ? QStringLiteral("loading") : QStringLiteral("complete");
                if (st != wantStatus) continue;
            }
            if ((!urlFilters.isEmpty() || !titleFilters.isEmpty()) && !redactTab(tabObject(t),extId).contains(QStringLiteral("url"))) continue;
            if (!urlFilters.isEmpty()) {
                bool matched = false;
                const QString u = t->urlString();
                for (const QJsonValue& f : urlFilters)
                    if (globMatch(f.toString(), u)) { matched = true; break; }
                if (!matched) continue;
            }
            if (!titleFilters.isEmpty()) {
                bool matched = false;
                const QString ti = t->displayTitle();
                for (const QJsonValue& f : titleFilters)
                    if (globMatch(f.toString(), ti)) { matched = true; break; }
                if (!matched) continue;
            }
            out.append(tabObject(t,extId));
        }
        replyApi(source, reqId, out);
        return;
    }
    if (action == QLatin1String("get")) {
        const qint64 id = idFrom(params.value(QStringLiteral("tabId")));
        BrowserTab* tab = findTab(id);
        if (!tab) { fail(QStringLiteral("No tab with id: %1").arg(id)); return; }
        replyApi(source, reqId, tabObject(tab,extId));
        return;
    }
    if (action == QLatin1String("create")) {
        QString urlStr = params.value(QStringLiteral("url")).toString();
        if (urlStr.isEmpty()) urlStr = QStringLiteral("deeptiz://newtab");
        QUrl targetUrl(urlStr);
        if (!targetUrl.isValid() || targetUrl.scheme().isEmpty())
            targetUrl = m_core->urlFromInput(urlStr);
        const bool active = params.value(QStringLiteral("active")).toBool(true);
        BrowserWindow* w = nullptr;
        if (params.contains(QStringLiteral("windowId"))) {
            qint64 wid = idFrom(params.value(QStringLiteral("windowId")));
            BrowserWindow* fw = focusedWindow();
            if (wid == -2) wid = fw ? windowId(fw) : -1;
            w = findWindow(wid);
            if (!w) { fail(QStringLiteral("No window with id: %1").arg(wid)); return; }
        } else {
            w = focusedWindow();
        }
        if (!w) {
            w = m_core->openWindow(QStringList{urlStr}, false, false);
            if (!w || !w->currentTab()) { fail(QStringLiteral("Could not create a window")); return; }
            if (params.value(QStringLiteral("pinned")).toBool(false))
                w->setTabPinned(w->currentTab(), true);
            replyApi(source, reqId, tabObject(w->currentTab(),extId));
            return;
        }
        BrowserTab* tab = w->addTab(targetUrl, active, false);
        if (!tab) { fail(QStringLiteral("Could not create a tab")); return; }
        if (params.value(QStringLiteral("pinned")).toBool(false)) w->setTabPinned(tab, true);
        replyApi(source, reqId, tabObject(tab,extId));
        return;
    }
    if (action == QLatin1String("update")) {
        BrowserTab* tab = nullptr;
        if (params.contains(QStringLiteral("tabId"))) {
            const qint64 id = idFrom(params.value(QStringLiteral("tabId")));
            tab = findTab(id);
        } else {
            tab = activeTab();
        }
        if (!tab) { fail(QStringLiteral("No tab with id")); return; }
        const QJsonObject props = params.value(QStringLiteral("props")).toObject();
        if (props.contains(QStringLiteral("url"))) {
            const QString urlStr = props.value(QStringLiteral("url")).toString();
            if (!urlStr.isEmpty()) {
                QUrl u(urlStr);
                if (!u.isValid() || u.scheme().isEmpty()) u = m_core->urlFromInput(urlStr);
                tab->loadUrl(u);
            }
        }
        if (props.contains(QStringLiteral("active")) && props.value(QStringLiteral("active")).toBool()) {
            if (BrowserWindow* w = tab->browserWindow()) w->setCurrentTab(tab);
        }
        if (props.contains(QStringLiteral("pinned"))) {
            if (BrowserWindow* w = tab->browserWindow())
                w->setTabPinned(tab, props.value(QStringLiteral("pinned")).toBool());
        }
        replyApi(source, reqId, tabObject(tab,extId));
        return;
    }
    if (action == QLatin1String("remove")) {
        QList<qint64> ids;
        const QJsonValue tv = params.value(QStringLiteral("tabIds"));
        if (tv.isArray()) {
            for (const QJsonValue& v : tv.toArray()) ids.append(idFrom(v));
        } else if (!tv.isUndefined() && !tv.isNull()) {
            ids.append(idFrom(tv));
        }
        QList<BrowserTab*> tabs;
        for (qint64 id : ids) {
            if (BrowserTab* t = findTab(id)) tabs.append(t);
        }
        for (BrowserTab* t : tabs) {
            if (BrowserWindow* w = t->browserWindow()) w->closeTab(t);
        }
        replyApi(source, reqId, QJsonValue::Null);
        return;
    }
    if (action == QLatin1String("reload")) {
        BrowserTab* tab = nullptr;
        if (params.contains(QStringLiteral("tabId")) && !params.value(QStringLiteral("tabId")).isNull())
            tab = findTab(idFrom(params.value(QStringLiteral("tabId"))));
        else
            tab = activeTab();
        if (!tab) { fail(QStringLiteral("No tab with id")); return; }
        const bool bypass = params.value(QStringLiteral("props")).toObject()
                                .value(QStringLiteral("bypassCache")).toBool(false);
        if (!tab->page()) {
            tab->ensureView(true);
        } else if (bypass) {
            tab->reloadIgnoringCache();
        } else {
            tab->reload();
        }
        replyApi(source, reqId, QJsonValue::Null);
        return;
    }
    if (action == QLatin1String("goBack") || action == QLatin1String("goForward")) {
        BrowserTab* tab = nullptr;
        if (params.contains(QStringLiteral("tabId")) && !params.value(QStringLiteral("tabId")).isNull())
            tab = findTab(idFrom(params.value(QStringLiteral("tabId"))));
        else
            tab = activeTab();
        if (!tab) { fail(QStringLiteral("No tab with id")); return; }
        if (action == QLatin1String("goBack")) tab->goBack();
        else tab->goForward();
        replyApi(source, reqId, QJsonValue::Null);
        return;
    }
    if (action == QLatin1String("sendMessage")) {
        const qint64 tabIdValue = idFrom(params.value(QStringLiteral("tabId")));
        BrowserTab* tab = findTab(tabIdValue);
        if (!tab) { fail(QStringLiteral("No tab with id: %1").arg(tabIdValue)); return; }
        if (!tab->page()) tab->ensureView(true);
        QWebEnginePage* page = tab->page();
        if (!page) { fail(QStringLiteral("Could not establish connection. Receiving end does not exist.")); return; }
        if (!dt::ordinaryWebPage(tab->url()) || !dt::ordinaryWebPage(page->url())) { fail(QStringLiteral("Restricted browser document")); return; }
        const QString deliveryId = QStringLiteral("sm%1").arg(++m_seq);
        const QJsonValue message = params.value(QStringLiteral("message"));
        m_contentPending.insert(pendingKey(page, deliveryId),
                                ContentPending{ source, reqId, extId });
        QJsonObject senderObj;
        senderObj.insert(QStringLiteral("id"), extId);
        senderObj.insert(QStringLiteral("url"), source ? source->url().toString() : QString());
        const QString js = QStringLiteral(
            "(function(){var b=window.__dtContentBus; if(!b || typeof b.deliver!=='function') return false;"
            "return !!b.deliver(%1,%2,%3,%4);})()")
            .arg(jsStr(extId), jsStr(deliveryId), jsValue(message), jsObject(senderObj));
        QPointer<QWebEnginePage> src(source);
        QPointer<QWebEnginePage> pg(page);
        page->runJavaScript(QStringLiteral("if (location.href === %1) {\n").arg(jsStr(page->url().toString(QUrl::FullyEncoded))) + js + QStringLiteral("\n}"), QWebEngineScript::ApplicationWorld,
            [this, src, reqId, deliveryId, pg](const QVariant& rv) {
                if (rv.toBool()) return;
                if (pg) m_contentPending.remove(pendingKey(pg.data(), deliveryId));
                if (src) replyApi(src, reqId, QJsonValue::Null,
                                  QStringLiteral("Could not establish connection. Receiving end does not exist."));
            });
        QTimer::singleShot(15000, this, [this, src, reqId]() {
            for (auto it = m_contentPending.begin(); it != m_contentPending.end();) {
                if (it.value().sender.data() == src.data() && it.value().reqId == reqId) {
                    it = m_contentPending.erase(it);
                    if (src) replyApi(src, reqId, QJsonValue::Null,
                                      QStringLiteral("The message port closed before a response was received."));
                    return;
                }
                ++it;
            }
        });
        return;
    }
    if (action == QLatin1String("executeScript")) {
        BrowserTab* tab = nullptr;
        if (params.contains(QStringLiteral("tabId")) && !params.value(QStringLiteral("tabId")).isNull())
            tab = findTab(idFrom(params.value(QStringLiteral("tabId"))));
        else
            tab = activeTab();
        if (!tab) { fail(QStringLiteral("No tab with id")); return; }
        const QJsonObject details = params.value(QStringLiteral("details")).toObject();
        const QString code = details.value(QStringLiteral("code")).toString();
        QString script = code;
        if (script.isEmpty() && details.contains(QStringLiteral("file"))) {
            QJsonArray files;
            const QJsonValue fv = details.value(QStringLiteral("file"));
            if (fv.isArray()) files = fv.toArray();
            else if (fv.isString()) files.append(fv.toString());
            QString err;
            script = resolveScriptFiles(extId, files, &err);
            if (!err.isEmpty()) { fail(err); return; }
        }
        if (script.isEmpty()) { fail(QStringLiteral("No code or file specified")); return; }
        if (!tab->page()) tab->ensureView(true);
        QWebEnginePage* page = tab->page();
        if (!page) { fail(QStringLiteral("Could not execute script in tab")); return; }
        if (!dt::ordinaryWebPage(tab->url()) || !dt::ordinaryWebPage(page->url())) { fail(QStringLiteral("Restricted browser document")); return; }
        if (!canScriptTab(extId,tab,source,false)) { fail(QStringLiteral("Extension lacks permission for this site")); return; }
        QPointer<QWebEnginePage> src(source);
        page->runJavaScript(QStringLiteral("if (location.href === %1) {\n").arg(jsStr(page->url().toString(QUrl::FullyEncoded))) + script + QStringLiteral("\n}"), QWebEngineScript::ApplicationWorld,
            [this, src, reqId](const QVariant& rv) {
                if (!src) return;
                QJsonArray out;
                out.append(QJsonValue::fromVariant(rv));
                replyApi(src, reqId, out);
            });
        return;
    }
    fail(QStringLiteral("API method is not implemented: tabs.") + action);
}

void ExtensionRuntime::handleWindowsAction(QWebEnginePage* source, const QString& extId, const QString& reqId,
                                           const QString& action, const QJsonObject& params)
{
    auto idFrom = [](const QJsonValue& v) -> qint64 {
        if (v.isString()) return v.toString().toLongLong();
        if (v.isDouble()) return qint64(v.toDouble());
        return -1;
    };
    auto fail = [this, source, reqId](const QString& msg) {
        replyApi(source, reqId, QJsonValue::Null, msg);
    };
    auto populateFrom = [](const QJsonObject& o) {
        return o.value(QStringLiteral("populate")).toBool(false);
    };
    auto getInfoFrom = [&](const QJsonObject& p) -> QJsonObject {
        if (p.contains(QStringLiteral("getInfo"))) return p.value(QStringLiteral("getInfo")).toObject();
        return p;
    };

    if (action == QLatin1String("getAll")) {
        const QJsonObject info = getInfoFrom(params);
        const bool populate = populateFrom(info);
        QJsonArray out;
        for (BrowserWindow* w : m_core->windows()) {
            if (w && !w->isPrivate()) out.append(windowObject(w,populate,extId));
        }
        replyApi(source, reqId, out);
        return;
    }
    if (action == QLatin1String("getCurrent") || action == QLatin1String("getLastFocused")) {
        const QJsonObject info = getInfoFrom(params);
        BrowserWindow* w = focusedWindow();
        if (!w) { fail(QStringLiteral("No current window")); return; }
        replyApi(source, reqId, windowObject(w,populateFrom(info),extId));
        return;
    }
    if (action == QLatin1String("get")) {
        const qint64 wid = idFrom(params.value(QStringLiteral("windowId")));
        BrowserWindow* w = findWindow(wid);
        if (!w) { fail(QStringLiteral("No window with id: %1").arg(wid)); return; }
        const QJsonObject info = params.value(QStringLiteral("getInfo")).toObject();
        replyApi(source, reqId, windowObject(w,populateFrom(info),extId));
        return;
    }
    if (action == QLatin1String("create")) {
        QStringList urls;
        const QJsonValue uv = params.value(QStringLiteral("url"));
        if (uv.isString()) {
            if (!uv.toString().isEmpty()) urls << uv.toString();
        } else if (uv.isArray()) {
            for (const QJsonValue& v : uv.toArray()) if (v.isString() && !v.toString().isEmpty()) urls << v.toString();
        }
        const bool incognito = params.value(QStringLiteral("incognito")).toBool(false);
        if (incognito) { fail(QStringLiteral("Extensions do not have private-window access")); return; }
        if (urls.isEmpty()) urls << QStringLiteral("deeptiz://newtab");
        BrowserWindow* w = m_core->openWindow(urls, incognito, false);
        if (!w) { fail(QStringLiteral("Could not create a window")); return; }
        if (params.contains(QStringLiteral("left")) || params.contains(QStringLiteral("top"))
            || params.contains(QStringLiteral("width")) || params.contains(QStringLiteral("height"))) {
            const int x = params.value(QStringLiteral("left")).toInt(w->x());
            const int y = params.value(QStringLiteral("top")).toInt(w->y());
            const int ww = params.value(QStringLiteral("width")).toInt(w->width());
            const int hh = params.value(QStringLiteral("height")).toInt(w->height());
            w->setGeometry(x, y, ww, hh);
        }
        const QString state = params.value(QStringLiteral("state")).toString();
        if (state == QLatin1String("maximized")) w->showMaximized();
        else if (state == QLatin1String("minimized")) w->showMinimized();
        else if (state == QLatin1String("fullscreen")) w->showFullScreen();
        const bool focused = params.value(QStringLiteral("focused")).toBool(true);
        if (focused && state != QLatin1String("minimized")) {
            if (state.isEmpty() || state == QLatin1String("normal")) w->showNormal();
            w->raise();
            w->activateWindow();
        }
        replyApi(source, reqId, windowObject(w,false,extId));
        return;
    }
    if (action == QLatin1String("update")) {
        const qint64 wid = idFrom(params.value(QStringLiteral("windowId")));
        BrowserWindow* w = findWindow(wid);
        if (!w) { fail(QStringLiteral("No window with id: %1").arg(wid)); return; }
        const QJsonObject props = params.value(QStringLiteral("props")).toObject();
        if (props.contains(QStringLiteral("left")) || props.contains(QStringLiteral("top"))
            || props.contains(QStringLiteral("width")) || props.contains(QStringLiteral("height"))) {
            const int x = props.value(QStringLiteral("left")).toInt(w->x());
            const int y = props.value(QStringLiteral("top")).toInt(w->y());
            const int ww = props.value(QStringLiteral("width")).toInt(w->width());
            const int hh = props.value(QStringLiteral("height")).toInt(w->height());
            w->setGeometry(x, y, ww, hh);
        }
        const QString state = props.value(QStringLiteral("state")).toString();
        if (state == QLatin1String("maximized")) w->showMaximized();
        else if (state == QLatin1String("minimized")) w->showMinimized();
        else if (state == QLatin1String("fullscreen")) w->showFullScreen();
        else if (state == QLatin1String("normal")) w->showNormal();
        if (props.value(QStringLiteral("focused")).toBool(false)) {
            if (!props.contains(QStringLiteral("state"))) {
                if (w->isMinimized()) w->showNormal();
            } else if (state == QLatin1String("normal")) {
                w->showNormal();
            }
            if (state != QLatin1String("minimized")) {
                w->raise();
                w->activateWindow();
            }
        } else if (props.value(QStringLiteral("drawAttention")).toBool(false)) {
            QApplication::alert(w);
        }
        replyApi(source, reqId, windowObject(w,false,extId));
        return;
    }
    if (action == QLatin1String("remove")) {
        const qint64 wid = idFrom(params.value(QStringLiteral("windowId")));
        BrowserWindow* w = findWindow(wid);
        if (!w) { fail(QStringLiteral("No window with id: %1").arg(wid)); return; }
        w->close();
        replyApi(source, reqId, QJsonValue::Null);
        return;
    }
    fail(QStringLiteral("API method is not implemented: windows.") + action);
}

void ExtensionRuntime::handleScriptingAction(QWebEnginePage* source, const QString& extId, const QString& reqId,
                                             const QString& action, const QJsonObject& params)
{
    auto idFrom = [](const QJsonValue& v) -> qint64 {
        if (v.isString()) return v.toString().toLongLong();
        if (v.isDouble()) return qint64(v.toDouble());
        return -1;
    };
    auto fail = [this, source, reqId](const QString& msg) {
        replyApi(source, reqId, QJsonValue::Null, msg);
    };
    auto targetTab = [&]() -> BrowserTab* {
        const QJsonObject target = params.value(QStringLiteral("target")).toObject();
        if (target.contains(QStringLiteral("tabId")))
            return findTab(idFrom(target.value(QStringLiteral("tabId"))));
        BrowserWindow* w = focusedWindow();
        return w ? w->currentTab() : nullptr;
    };

    if (action == QLatin1String("executeScript")) {
        BrowserTab* tab = targetTab();
        if (!tab) { fail(QStringLiteral("No tab with id")); return; }
        if (!tab->page()) tab->ensureView(true);
        QWebEnginePage* page = tab->page();
        if (!page) { fail(QStringLiteral("Could not access tab page")); return; }
        if (!dt::ordinaryWebPage(tab->url()) || !dt::ordinaryWebPage(page->url())) { fail(QStringLiteral("Restricted browser document")); return; }
        if (!canScriptTab(extId,tab,source,true)) { fail(QStringLiteral("Extension lacks permission for this site")); return; }
        QString script;
        QString err;
        const QJsonArray files = params.value(QStringLiteral("files")).toArray();
        if (!files.isEmpty()) {
            script = resolveScriptFiles(extId, files, &err);
            if (!err.isEmpty()) { fail(err); return; }
        } else if (params.contains(QStringLiteral("funcSource"))) {
            const QString func = params.value(QStringLiteral("funcSource")).toString();
            const QJsonValue args = params.contains(QStringLiteral("args"))
                                        ? params.value(QStringLiteral("args")) : QJsonValue(QJsonArray());
            script = QStringLiteral("(function(){var __fn=(") + func + QStringLiteral(");var __args=")
                     + jsValue(args) + QStringLiteral(";return __fn.apply(null, __args);})()");
        } else {
            fail(QStringLiteral("Either 'func' or 'files' must be specified."));
            return;
        }
        if (script.isEmpty()) { fail(QStringLiteral("No script to execute")); return; }
        const quint32 world = params.value(QStringLiteral("world")).toString() == QLatin1String("MAIN")
                                  ? quint32(QWebEngineScript::MainWorld)
                                  : quint32(QWebEngineScript::ApplicationWorld);
        QPointer<QWebEnginePage> src(source);
        page->runJavaScript(QStringLiteral("if (location.href === %1) {\n").arg(jsStr(page->url().toString(QUrl::FullyEncoded))) + script + QStringLiteral("\n}"), world, [this, src, reqId](const QVariant& rv) {
            if (!src) return;
            QJsonObject item;
            item.insert(QStringLiteral("frameId"), 0);
            item.insert(QStringLiteral("result"), QJsonValue::fromVariant(rv));
            QJsonArray out;
            out.append(item);
            replyApi(src, reqId, out);
        });
        return;
    }
    if (action == QLatin1String("insertCSS") || action == QLatin1String("removeCSS")) {
        BrowserTab* tab = targetTab();
        if (!tab) { fail(QStringLiteral("No tab with id")); return; }
        if (!tab->page()) tab->ensureView(true);
        QWebEnginePage* page = tab->page();
        if (!page) { fail(QStringLiteral("Could not access tab page")); return; }
        if (!dt::ordinaryWebPage(tab->url()) || !dt::ordinaryWebPage(page->url())) { fail(QStringLiteral("Restricted browser document")); return; }
        if (!canScriptTab(extId,tab,source,true)) { fail(QStringLiteral("Extension lacks permission for this site")); return; }
        QString css = params.value(QStringLiteral("css")).toString();
        const QJsonArray files = params.value(QStringLiteral("files")).toArray();
        if (!files.isEmpty()) {
            QString err;
            const QString fromFiles = resolveScriptFiles(extId, files, &err);
            if (!err.isEmpty()) { fail(err); return; }
            css += fromFiles;
        }
        const QString key = QString::number(qHash(css, 0), 16);
        QString js;
        if (action == QLatin1String("insertCSS")) {
            js = QStringLiteral(
                "(function(){var id=%1,key=%2,css=%3;var all=document.querySelectorAll('style');"
                "for(var i=all.length-1;i>=0;i--){if(all[i].getAttribute('data-deeptiz-ext-css')===id&&"
                "all[i].getAttribute('data-deeptiz-css-key')===key)all[i].remove();}"
                "var el=document.createElement('style');el.setAttribute('data-deeptiz-ext-css',id);"
                "el.setAttribute('data-deeptiz-css-key',key);el.textContent=css;"
                "(document.head||document.documentElement).appendChild(el);})()")
                .arg(jsStr(extId), jsStr(key), jsStr(css));
        } else {
            js = QStringLiteral(
                "(function(){var id=%1,key=%2;var all=document.querySelectorAll('style');"
                "for(var i=all.length-1;i>=0;i--){if(all[i].getAttribute('data-deeptiz-ext-css')===id&&"
                "all[i].getAttribute('data-deeptiz-css-key')===key)all[i].remove();}})()")
                .arg(jsStr(extId), jsStr(key));
        }
        QPointer<QWebEnginePage> src(source);
        page->runJavaScript(QStringLiteral("if (location.href === %1) {\n").arg(jsStr(page->url().toString(QUrl::FullyEncoded))) + js + QStringLiteral("\n}"), QWebEngineScript::ApplicationWorld,
            [this, src, reqId](const QVariant&) {
                if (src) replyApi(src, reqId, QJsonValue::Null);
            });
        return;
    }
    fail(QStringLiteral("API method is not implemented: scripting.") + action);
}

bool ExtensionRuntime::canScriptTab(const QString& id,BrowserTab* tab,QWebEnginePage* source,bool modern) const
{
    if (!tab || tab->isPrivate() || !tab->page() || !dt::ordinaryWebPage(tab->page()->url()) || tab->page()->url()!=tab->url()
        || !m_core || !m_core->extensions()) return false;
    const auto manifest=m_core->extensions()->manifestFor(id);
    if (modern && !dt::extensionHasPermission(manifest,QStringLiteral("scripting"))) return false;
    if (dt::extensionHasHost(manifest,tab->url())) return true;
    if (!dt::extensionHasPermission(manifest,QStringLiteral("activeTab"))) return false;
    const auto* entry=const_cast<ExtensionRuntime*>(this)->entryFor(source);
    // Keep activeTab scoped to the popup that the user opened and that exact
    // document. Do not silently extend it to background pages or new tabs.
    return entry && !entry->background && entry->gestureTab==tab && entry->gestureUrl==tab->url()
        && tab->browserWindow() && tab->browserWindow()->currentTab()==tab;
}

bool ExtensionRuntime::canReadTab(const QString& extId,const QUrl& url) const
{
    return m_core && m_core->extensions() && dt::extensionCanReadTab(m_core->extensions()->manifestFor(extId),url);
}
QJsonObject ExtensionRuntime::redactTab(const QJsonObject& tab,const QString& id) const
{
    if (canReadTab(id,QUrl(tab.value(QStringLiteral("url")).toString()))) return tab;
    const auto manifest=m_core && m_core->extensions()?m_core->extensions()->manifestFor(id):QJsonObject{};
    if (dt::extensionHasPermission(manifest,QStringLiteral("activeTab"))) {
        auto* target=findTab(qint64(tab.value(QStringLiteral("id")).toDouble(-1)));
        for (const auto& entry:m_pages) if (entry.extId==id && entry.page && target && entry.gestureTab==target &&
            entry.gestureUrl==target->url() && target->browserWindow()->currentTab()==target &&
            dt::isOwnExtensionDocument(entry.page->url(),id)) return tab;
    }
    QJsonObject out=tab;
    for (const QString& key : {QStringLiteral("url"), QStringLiteral("pendingUrl"), QStringLiteral("title"), QStringLiteral("favIconUrl")})
        out.remove(key);
    return out;
}

void ExtensionRuntime::broadcastEvent(const QString& event, const QJsonArray& args, QWebEnginePage* except)
{
    if (event.isEmpty()) return;
    for (const PageEntry& e : m_pages) {
        if (!e.page || e.page.data()==except) continue;
        QJsonArray delivered=args;
        if (event==QLatin1String("tabs.onCreated") && args.size()==1)
            delivered[0]=redactTab(args.at(0).toObject(),e.extId);
        if (event==QLatin1String("tabs.onUpdated") && args.size()==3) {
            const QJsonObject tab=redactTab(args.at(2).toObject(),e.extId);
            QJsonObject change=args.at(1).toObject();
            for (const QString& key : {QStringLiteral("url"),QStringLiteral("title"),QStringLiteral("pendingUrl"),QStringLiteral("favIconUrl")})
                if (!tab.contains(key)) change.remove(key);
            if (change.isEmpty()) continue;
            delivered[1]=change; delivered[2]=tab;
        }
        sendJs(e.page,QStringLiteral("window.__dtExtEvent && window.__dtExtEvent(%1, %2);").arg(jsStr(event),jsArray(delivered)));
    }
}

void ExtensionRuntime::pollEvents()
{
    if (!m_core) return;
    QList<BrowserTab*> orderedTabs;
    QList<BrowserWindow*> orderedWindows;
    QSet<BrowserTab*> aliveTabs;
    QSet<BrowserWindow*> aliveWindows;
    QHash<qint64, QJsonObject> newTabSnaps;
    QHash<qint64, QJsonObject> newWinSnaps;
    QHash<qint64, qint64> newWinCurrent;
    for (BrowserWindow* w : m_core->windows()) {
        if (!w || w->isPrivate()) continue;
        orderedWindows.append(w);
        aliveWindows.insert(w);
        const qint64 wid = windowId(w);
        newWinSnaps.insert(wid, windowObject(w, false));
        newWinCurrent.insert(wid, w->currentTab() ? tabId(w->currentTab()) : 0);
        for (BrowserTab* t : w->tabs()) {
            if (!t) continue;
            orderedTabs.append(t);
            aliveTabs.insert(t);
            const qint64 tid = tabId(t);
            newTabSnaps.insert(tid, tabObject(t));
        }
    }
    if (m_eventPollReady) {
        for (auto it = m_tabSnapshots.constBegin(); it != m_tabSnapshots.constEnd(); ++it) {
            if (newTabSnaps.contains(it.key())) continue;
            const QJsonObject old = it.value();
            const qint64 oldWid = qint64(old.value(QStringLiteral("windowId")).toDouble());
            QJsonObject info;
            info.insert(QStringLiteral("windowId"), double(oldWid));
            info.insert(QStringLiteral("isWindowClosing"), !newWinSnaps.contains(oldWid));
            QJsonArray args;
            args.append(double(it.key()));
            args.append(info);
            broadcastEvent(QStringLiteral("tabs.onRemoved"), args);
        }
        for (auto it = m_windowSnapshots.constBegin(); it != m_windowSnapshots.constEnd(); ++it) {
            if (newWinSnaps.contains(it.key())) continue;
            broadcastEvent(QStringLiteral("windows.onRemoved"), QJsonArray{double(it.key())});
        }
        for (BrowserWindow* w : orderedWindows) {
            const qint64 wid = windowId(w);
            if (!m_windowSnapshots.contains(wid)) {
                broadcastEvent(QStringLiteral("windows.onCreated"), QJsonArray{windowObject(w, false)});
            }
        }
        for (BrowserTab* t : orderedTabs) {
            const qint64 tid = tabId(t);
            if (!m_tabSnapshots.contains(tid)) {
                QJsonArray args;
                args.append(tabObject(t));
                broadcastEvent(QStringLiteral("tabs.onCreated"), args);
            }
        }
        for (BrowserTab* t : orderedTabs) {
            const qint64 tid = tabId(t);
            if (!m_tabSnapshots.contains(tid)) continue;
            const QJsonObject oldSnap = m_tabSnapshots.value(tid);
            const QJsonObject newSnap = newTabSnaps.value(tid);
            QJsonObject change;
            if (oldSnap.value(QStringLiteral("url")) != newSnap.value(QStringLiteral("url")))
                change.insert(QStringLiteral("url"), newSnap.value(QStringLiteral("url")));
            if (oldSnap.value(QStringLiteral("title")) != newSnap.value(QStringLiteral("title")))
                change.insert(QStringLiteral("title"), newSnap.value(QStringLiteral("title")));
            if (oldSnap.value(QStringLiteral("status")) != newSnap.value(QStringLiteral("status")))
                change.insert(QStringLiteral("status"), newSnap.value(QStringLiteral("status")));
            if (!change.isEmpty()) {
                QJsonArray args;
                args.append(double(tid));
                args.append(change);
                args.append(newSnap);
                broadcastEvent(QStringLiteral("tabs.onUpdated"), args);
            }
        }
        for (BrowserWindow* w : orderedWindows) {
            const qint64 wid = windowId(w);
            if (!m_windowSnapshots.contains(wid)) continue;
            const qint64 oldCur = m_windowCurrentTab.value(wid, -1);
            const qint64 newCur = newWinCurrent.value(wid, 0);
            if (newCur > 0 && oldCur != newCur) {
                QJsonObject info;
                info.insert(QStringLiteral("tabId"), double(newCur));
                info.insert(QStringLiteral("windowId"), double(wid));
                broadcastEvent(QStringLiteral("tabs.onActivated"), QJsonArray{info});
            }
        }
    }
    for (auto it = m_tabIds.begin(); it != m_tabIds.end();) {
        if (!aliveTabs.contains(it.key())) it = m_tabIds.erase(it);
        else ++it;
    }
    for (auto it = m_windowIds.begin(); it != m_windowIds.end();) {
        if (!aliveWindows.contains(it.key())) it = m_windowIds.erase(it);
        else ++it;
    }
    m_tabSnapshots = newTabSnaps;
    m_windowSnapshots = newWinSnaps;
    m_windowCurrentTab = newWinCurrent;
    BrowserWindow* fw = focusedWindow();
    const qint64 newFocus = fw ? windowId(fw) : -1;
    if (m_eventPollReady && newFocus != m_focusedWindowId) {
        broadcastEvent(QStringLiteral("windows.onFocusChanged"), QJsonArray{double(newFocus)});
    }
    m_focusedWindowId = newFocus;
    if (fw) m_lastFocusedWindow = fw;
    m_eventPollReady = true;
}

void ExtensionRuntime::refreshBackgrounds()
{
    if (m_core && m_core->extensions()) {
        for (auto it=m_networks.begin();it!=m_networks.end();) {
            if (!m_core->extensions()->isEnabled(it.key())) { it.value()->deleteLater();it=m_networks.erase(it); }
            else ++it;
        }
    }
    if (!m_core || !m_core->extensions()) return;
    const auto enabled=m_core->extensions()->enabledExtensions();
    // Nobody can consume extension events while every extension is disabled.
    // Preserve allocated tab/window IDs; QObject destruction already cleans
    // these maps. Seed a fresh snapshot before a newly enabled background
    // starts, and retain the original 400 ms cadence whenever enabled.
    if(m_eventTimer && enabled.isEmpty()) {
        m_eventTimer->stop();
        m_tabSnapshots.clear();
        m_windowSnapshots.clear();
        m_windowCurrentTab.clear();
        m_eventPollReady=false;
    } else if(m_eventTimer && !m_eventTimer->isActive()) {
        m_eventPollReady=false;
        pollEvents();
        m_eventTimer->start();
    }
    QHash<QString, ExtensionInfo> want;
    for (const ExtensionInfo& info : enabled) {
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
    profile->settings()->setAttribute(QWebEngineSettings::LocalContentCanAccessFileUrls, false);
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
        }
        dt::retireAiWebContext(b.page, b.profile);
    }
    if (m_proxyPac.contains(id) || m_proxyValues.contains(id)) {
        m_proxyPac.remove(id);
        m_proxyValues.remove(id);
        LocalProxy::instance().clearProxy();
    }
    runtimeLog(QStringLiteral("stopped background ext=%1").arg(id));
}
