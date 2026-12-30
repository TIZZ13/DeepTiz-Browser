#include "bookmarkupdates.h"
#include <QDateTime>
#include <QCryptographicHash>
#include <QHostAddress>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>
#include <memory>
#include <QSaveFile>
#include <utility>
namespace dt {
namespace {
constexpr int localLimit=512, limit=128, maxBody=256*1024;
qint64 now(){return QDateTime::currentSecsSinceEpoch();}
const QRegularExpression gh(QStringLiteral("^/([A-Za-z0-9](?:[A-Za-z0-9-]{0,38}))/([A-Za-z0-9_.-]{1,100})(?:/releases)?/?$"));
const QRegularExpression steam(QStringLiteral("^/app/([1-9][0-9]{0,9})(?:/[A-Za-z0-9_-]{1,160})?/?$"));
QString cleanLabel(QString s){s.remove(QRegularExpression(QStringLiteral("[\\p{Cc}\\p{Cf}]")));return s.simplified().left(160);}
}
QString BookmarkUpdates::keyFor(const QUrl &u){
    if (!u.isValid() || u.scheme()!="https" || u.authority()!=u.host() || u.hasQuery() || u.hasFragment())return {};
    const QString p=u.path(QUrl::FullyEncoded);
    if(u.host()=="github.com"){auto m=gh.match(p);if(m.hasMatch() && m.captured(2)!="." && m.captured(2)!="..")return "gh:"+m.captured(1).toLower()+"/"+m.captured(2).toLower();}
    if(u.host()=="store.steampowered.com"){auto m=steam.match(p);if(m.hasMatch()&&m.captured(1).toULongLong()<=4294967295ULL)return "steam:"+m.captured(1);}
    return {};
}
QString BookmarkUpdates::localKeyFor(const QUrl&u){
    if(!u.isValid()||(u.scheme()!="https"&&u.scheme()!="http")||u.authority()!=u.host()||u.hasQuery()||u.hasFragment()||u.toEncoded().size()>1024)return {};
    const QString host=u.host().toLower(), path=u.path(QUrl::FullyDecoded).toLower();
    if(host=="github.com"||host=="store.steampowered.com"||host.endsWith(".")||!host.contains('.')||!QHostAddress(host).isNull())return {};
    static const QRegularExpression localHost(QStringLiteral(R"((?:^|\.)(?:localhost|local|localdomain|internal|corp|home|lan|test|invalid|onion|i2p|arpa|nip\.io|sslip\.io|localtest\.me)$)"));
    static const QRegularExpression sensitiveHost(QStringLiteral(R"((?:^|\.)(?:mail|webmail|account|accounts|login|auth|sso|vault|banking|billing|calendar|drive|intranet|admin|portal|dashboard|app|my|crm|vpn|idp|cloud|console|payments|checkout|patient|patients|health|secure|chat|office)(?:\.|$))"));
    static const QRegularExpression sensitivePath(QStringLiteral(R"((?:^|[/._-])(?:login|logon|signin|sign-in|session|logout|signout|account|accounts|user|users|me|my|private|internal|admin|dashboard|checkout|cart|orders?|billing|bank|banking|payment|auth|oauth|sso|token|key|search|mail|messages|inbox|profile|settings|password|reset|invite|share|shared|documents|patient|history|secure|console|api|form|edit|drafts?|чат|кабинет|корзина|профиль|заказы)(?:$|[/._-]))"));
    static const QRegularExpression opaque(QStringLiteral(R"((?:[0-9a-f]{24,}|[0-9a-f]{8}-(?:[0-9a-f]{4}-){3}[0-9a-f]{12}|[A-Za-z0-9_]{48,}|\s|[@\\?#]))"));
    if(localHost.match(host).hasMatch()||sensitiveHost.match(host).hasMatch()||sensitivePath.match(path).hasMatch()||opaque.match(path).hasMatch())return {};
    return "local:"+QString::fromLatin1(QCryptographicHash::hash(u.toEncoded(),QCryptographicHash::Sha256).toHex());
}
QString BookmarkUpdates::bookmarkKey(const QUrl&u){auto k=keyFor(u);return k.isEmpty()?localKeyFor(u):k;}
bool BookmarkUpdates::publicResponse(const QMultiMap<QByteArray,QByteArray>&headers){
    if(headers.size()>128)return false;
    bool html=false;for(auto i=headers.begin();i!=headers.end();++i){
        const auto key=i.key().toLower();
        if(key=="set-cookie"||key=="www-authenticate"||key=="proxy-authenticate")return false;
        if(key!="content-type"&&key!="cache-control"&&key!="vary"&&key!="x-robots-tag")continue;
        if(i.value().size()>2048)return false;
        const auto v=i.value().toLower();
        if(key=="content-type")html=v.split(';').value(0).trimmed()=="text/html";
        if(key=="cache-control"&&(v.contains("private")||v.contains("no-store")))return false;
        if(key=="vary"&&(v.contains("cookie")||v.contains("authorization")||v.trimmed()=="*"))return false;
        if(key=="x-robots-tag"&&(v.contains("noindex")||v.contains("noarchive")))return false;
    }return html;
}
void BookmarkUpdates::compareLocal(const QUrl&u,const QString&summary,bool foreground){
    if(!active())return;const auto k=localKeyFor(u);if(k.isEmpty()||!m_saved.contains(k))return;
    if(summary.isEmpty()||summary.size()>1200){if(m_local.remove(k)){save();emit changed();}return;}
    const auto sig=QString::fromLatin1(QCryptographicHash::hash(summary.toUtf8(),QCryptographicHash::Sha256).toHex());
    auto i=m_local.find(k);if(i==m_local.end()){if(m_local.size()>=localLimit)return;m_local.insert(k,{sig,false});save();return;}
    if(i->fingerprint!=sig){i->fingerprint=sig;i->unread=true;save();emit changed();}
    else if(foreground && i->unread){i->unread=false;save();emit changed();}
}
QUrl BookmarkUpdates::endpoint(const QString &key){
    if(key.startsWith("gh:") && keyFor(QUrl("https://github.com/"+key.mid(3)))==key)
        return QUrl("https://api.github.com/repos/"+key.mid(3)+"/releases/latest");
    if(key.startsWith("steam:") && keyFor(QUrl("https://store.steampowered.com/app/"+key.mid(6)))==key)
        return QUrl("https://api.steampowered.com/ISteamNews/GetNewsForApp/v2/?appid="+key.mid(6)+"&count=1&maxlength=32&feeds=steam_community_announcements");
    return {};
}
QNetworkRequest BookmarkUpdates::requestFor(const QString&key){
    QNetworkRequest req(endpoint(key));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
    req.setAttribute(QNetworkRequest::CookieLoadControlAttribute,QNetworkRequest::Manual);
    req.setAttribute(QNetworkRequest::CookieSaveControlAttribute,QNetworkRequest::Manual);
    req.setAttribute(QNetworkRequest::AuthenticationReuseAttribute,QNetworkRequest::Manual);
    req.setAttribute(QNetworkRequest::CacheLoadControlAttribute,QNetworkRequest::AlwaysNetwork);
    req.setAttribute(QNetworkRequest::CacheSaveControlAttribute,false);
    req.setRawHeader("Accept","application/json"); req.setRawHeader("User-Agent","DeepTiz-BookmarkUpdates");
    req.setTransferTimeout(10000); return req;
}
bool BookmarkUpdates::decode(const QString &key,const QByteArray &body,QString&value,QString&label){
    if(body.size()>maxBody || !endpoint(key).isValid())return false;
    auto o=QJsonDocument::fromJson(body).object();
    if(key.startsWith("gh:")){
        if(o.value("draft").toBool(true)||o.value("prerelease").toBool(true))return false;
        label=cleanLabel(o.value("tag_name").toString()); value=QString::number(o.value("id").toInteger());
        return !label.isEmpty()&&value.toLongLong()>0;
    }
    const auto n=o.value("appnews").toObject();
    if(QString::number(n.value("appid").toInteger())!=key.mid(6))return false;
    auto items=n.value("newsitems").toArray();if(items.isEmpty())return false;
    auto item=items.first().toObject(); if(item.value("feedname").toString()!="steam_community_announcements")return false;
    value=item.value("gid").toString();label=cleanLabel(item.value("title").toString());
    static const QRegularExpression numeric("^[0-9]{1,24}$");return numeric.match(value).hasMatch()&&!label.isEmpty();
}
BookmarkUpdates::BookmarkUpdates(QString path,QObject *parent,QNetworkAccessManager*testTransport):QObject(parent),m_path(std::move(path)),m_net(testTransport){
    m_timer.setSingleShot(true);m_timer.setTimerType(Qt::CoarseTimer);
    connect(&m_timer,&QTimer::timeout,this,&BookmarkUpdates::fetchDue);
}
void BookmarkUpdates::load(){
    m_loaded=true;QFile f(m_path);if(!f.open(QIODevice::ReadOnly)||f.size()>256*1024)return;
    const auto obj=QJsonDocument::fromJson(f.readAll()).object();
    for(auto it=obj.begin();it!=obj.end();++it){
        if(it.key().startsWith("local:")){
            static const QRegularExpression safeKey("^local:[a-f0-9]{64}$"),digest("^[a-f0-9]{64}$");
            const auto o=it.value().toObject();const auto h=o.value("h").toString();
            if(m_local.size()<localLimit&&safeKey.match(it.key()).hasMatch()&&digest.match(h).hasMatch())m_local.insert(it.key(),{h,o.value("new").toBool()});
            continue;
        }
        if(m_rows.size()>=limit||!endpoint(it.key()).isValid())continue;auto o=it.value().toObject();Row r;
        r.value=o.value("v").toString().left(160);r.label=cleanLabel(o.value("label").toString());r.unread=o.value("new").toBool()&&!r.value.isEmpty();
        r.failures=qBound(0,o.value("fails").toInt(),8);r.due=qBound<qint64>(0,o.value("due").toInteger(),now()+7*86400);
        m_rows.insert(it.key(),r);
    }
}
void BookmarkUpdates::save()const{
    if(!m_loaded)return;
    if(m_rows.isEmpty()&&m_local.isEmpty()){QFile::remove(m_path);return;}
    QJsonObject obj;for(auto it=m_rows.begin();it!=m_rows.end();++it){const Row&r=it.value();obj.insert(it.key(),QJsonObject{{"v",r.value},{"label",r.label},{"new",r.unread},{"due",r.due},{"fails",r.failures}});}
    for(auto i=m_local.begin();i!=m_local.end();++i)obj.insert(i.key(),QJsonObject{{"h",i->fingerprint},{"new",i->unread}});
    QSaveFile f(m_path);if(f.open(QIODevice::WriteOnly)){f.setPermissions(QFile::ReadOwner|QFile::WriteOwner);f.write(QJsonDocument(obj).toJson(QJsonDocument::Compact));f.commit();}
}
void BookmarkUpdates::cancel(){m_timer.stop();if(m_reply){auto*r=m_reply.data();m_reply=nullptr;m_current.clear();disconnect(r,nullptr,this,nullptr);r->abort();r->deleteLater();}}
void BookmarkUpdates::setEnabled(bool b){
    if(!b){const bool notify=m_enabled;m_enabled=false;++m_generation;cancel();m_rows.clear();m_local.clear();m_loaded=true;QFile::remove(m_path);if(notify)emit changed();return;}
    if(m_enabled)return;++m_generation;m_enabled=true;if(!m_loaded)load();m_earliest=now()+90;schedule();
}
void BookmarkUpdates::setSessionAllowed(bool b){if(m_normalOnly==b)return;m_normalOnly=b;++m_generation;if(!b)cancel();else {m_earliest=now()+90;schedule();}}
void BookmarkUpdates::setBookmarks(const QSet<QString>&keys){
    m_saved=keys;bool removed=false;for(auto it=m_rows.begin();it!=m_rows.end();){if(!m_saved.contains(it.key())){it=m_rows.erase(it);removed=true;}else ++it;}
    for(auto it=m_local.begin();it!=m_local.end();){if(!m_saved.contains(it.key())){it=m_local.erase(it);removed=true;}else ++it;}
    if(removed){if(!m_current.isEmpty()&&!m_saved.contains(m_current))cancel();save();emit changed();}schedule();
}
bool BookmarkUpdates::mayObserve(const QUrl&u)const{if(!active()||m_saved.isEmpty())return false;auto k=bookmarkKey(u);return !k.isEmpty()&&m_saved.contains(k);}
void BookmarkUpdates::observe(const QUrl&u,bool publicPage,bool read){
    if(!mayObserve(u))return;auto k=keyFor(u);if(k.isEmpty())return;
    if(!publicPage){if(m_rows.remove(k)){if(k==m_current)cancel();save();emit changed();}return;}
    if(!m_rows.contains(k)&&m_rows.size()<limit){m_rows.insert(k,Row{});save();schedule();}
    if(read)markRead(u);
}
void BookmarkUpdates::markRead(const QUrl&u){if(!active())return;auto i=m_rows.find(keyFor(u));if(i!=m_rows.end()&&i->unread){i->unread=false;save();emit changed();}}
QVariantMap BookmarkUpdates::unread(const QUrl&u)const{
    if(!active())return {};auto k=bookmarkKey(u);
    if(k.startsWith("local:")){const auto i=m_local.constFind(k);return i!=m_local.constEnd()&&i->unread?QVariantMap{{"kind","page"}}:QVariantMap{};}
    auto i=m_rows.constFind(k);if(i==m_rows.constEnd()||!i->unread)return {};
    return {{"kind",k.startsWith("gh:")?"release":"news"},{"label",i->label}};
}
QVariantList BookmarkUpdates::publicUpdates()const{
    QVariantList out;if(!active())return out;
    for(auto i=m_rows.cbegin();i!=m_rows.cend();++i){
        if(!i->unread||i->label.isEmpty())continue;
        const bool gh=i.key().startsWith("gh:");
        const QString url=gh?("https://github.com/"+i.key().mid(3)):("https://store.steampowered.com/app/"+i.key().mid(6)+"/");
        const QString id="bookmark:"+QString::fromLatin1(QCryptographicHash::hash((i.key()+"|"+i->value).toUtf8(),QCryptographicHash::Sha256).toHex());
        out<<QVariantMap{{"id",id},{"key",i.key()},{"url",url},{"kind",gh?"release":"news"},{"source",gh?QStringLiteral("GitHub · ")+i.key().mid(3):QStringLiteral("Steam")},{"detail",i->label}};
    }
    return out;
}
void BookmarkUpdates::schedule(){if(!active()||m_rows.isEmpty()||m_reply){m_timer.stop();return;}
    auto due=now()+7*86400;for(auto i=m_rows.begin();i!=m_rows.end();++i)due=qMin(due,i->due);
    m_timer.start(int(qBound<qint64>(1LL,qMax(due,m_earliest)-now(),7LL*86400))*1000);
}
void BookmarkUpdates::fetchDue(){
    if(!active()||m_reply)return;const auto t=now();if(t<m_earliest){schedule();return;}
    QString key;qint64 earliest=0;for(auto i=m_rows.begin();i!=m_rows.end();++i)if(i->due<=t&&(key.isEmpty()||i->due<earliest)){key=i.key();earliest=i->due;}
    if(key.isEmpty()){schedule();return;} if(!m_net)m_net=new QNetworkAccessManager(this);
    m_current=key;auto*r=m_net->get(requestFor(key));m_reply=r;r->setReadBufferSize(maxBody+1);
    auto body=std::make_shared<QByteArray>();
    auto read=[r,body](){if(!r->isOpen()||body->size()>maxBody)return;body->append(r->read(maxBody+1-body->size()));if(body->size()>maxBody)r->abort();};
    connect(r,&QIODevice::readyRead,this,read);
    QTimer::singleShot(15000,r,[r](){if(!r->isFinished())r->abort();});
    connect(r,&QNetworkReply::finished,this,[this,r,key,body,read](){
        read();m_reply=nullptr;m_current.clear();r->deleteLater();if(!active()||!m_rows.contains(key)){schedule();return;}
        const qint64 t=now();int status=r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();auto&row=m_rows[key];
        QString v,l;bool changedUi=false;
        if(!r->error()&&status==200&&decode(key,*body,v,l)){
            if(!row.value.isEmpty()&&v!=row.value){row.unread=true;changedUi=true;}
            row.value=v;row.label=l;row.due=t+86400;row.failures=0;
        }else if(status==401||status==403||status==404||status==410){
            if(status==403&&r->rawHeader("X-RateLimit-Remaining")=="0"){row.due=t+86400;}else {changedUi=row.unread;m_rows.remove(key);}
        }else {row.failures=qMin(row.failures+1,8);row.due=t+qMax<qint64>(qMin(7*86400,3600*(1<<row.failures)),qBound<qint64>(0LL,r->rawHeader("Retry-After").toLongLong(),7LL*86400));}
        m_earliest=t+90;save();if(changedUi)emit changed();schedule();
    });
}
void BookmarkUpdates::shutdown(){m_normalOnly=false;cancel();}
}
