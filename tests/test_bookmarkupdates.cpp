#include "bookmarkupdates.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTemporaryDir>
#include <QFileInfo>
#include <QDebug>
#include <cstring>
#include <cstdlib>
namespace {
#define VERIFY(x) do { if(!(x)){qFatal("check failed on line %d: %s",__LINE__,#x);} }while(0)
class FakeReply final:public QNetworkReply{
public:
    QByteArray data; qsizetype pos=0; bool aborted=false;
    FakeReply(const QNetworkRequest&q,QObject*p):QNetworkReply(p){setRequest(q);setUrl(q.url());open(ReadOnly|Unbuffered);}
    void abort() override{aborted=true;if(!isFinished()){setError(OperationCanceledError,"cancelled");setFinished(true);emit finished();}}
    void deliver(int status,QByteArray payload){setAttribute(QNetworkRequest::HttpStatusCodeAttribute,status);if(status==302)setAttribute(QNetworkRequest::RedirectionTargetAttribute,QUrl("https://example.invalid"));data=payload;emit readyRead();if(!isFinished()){setFinished(true);emit finished();}}
    qint64 bytesAvailable()const override{return data.size()-pos+QIODevice::bytesAvailable();}
protected:qint64 readData(char*buf,qint64 n)override{auto len=qMin<qint64>(n,data.size()-pos);if(!len)return -1;std::memcpy(buf,data.constData()+pos,len);pos+=len;return len;}
};
class Mock final:public QNetworkAccessManager{
public:QList<QNetworkRequest> sent;FakeReply*last=nullptr;
protected:QNetworkReply*createRequest(Operation op,const QNetworkRequest&q,QIODevice*d)override{VERIFY(op==GetOperation&&!d);sent<<q;return last=new FakeReply(q,this);}
};
}
namespace dt{
class BookmarkUpdatesTest{
public:static void run(){
    const QUrl sample("https://github.com/Test/Fixture"), steam("https://store.steampowered.com/app/1234/Fixture/");
    const auto key=BookmarkUpdates::keyFor(sample);VERIFY(key=="gh:test/fixture");VERIFY(BookmarkUpdates::keyFor(steam)=="steam:1234");
    for(const char*s:{"http://github.com/a/b","https://user:pass@github.com/a/b","https://github.com/a/b?secret=yes","https://github.com/a/b#secret","https://github.com:443/a/b","https://github.com/a/b/issues","https://example.com/a/b","https://github.com.evil/a/b","https://127.0.0.1/a/b","file:///tmp/x","https://store.steampowered.com/account/","https://store.steampowered.com/app/4294967296/x","https://github.com/a/b%2Fc"})VERIFY(BookmarkUpdates::keyFor(QUrl(s)).isEmpty());
    QString v,l;auto post=R"({"appnews":{"appid":1234,"newsitems":[{"feedname":"steam_community_announcements","gid":"1122","title":"Update"}]}})";
    VERIFY(BookmarkUpdates::decode("steam:1234",post,v,l)&&v=="1122"&&l=="Update");VERIFY(!BookmarkUpdates::decode("steam:1235",post,v,l));VERIFY(!BookmarkUpdates::endpoint("gh:malformed?x").isValid());
    QTemporaryDir d;VERIFY(d.isValid());auto path=d.filePath("state.json");Mock mock;BookmarkUpdates b(path,nullptr,&mock);
    b.setEnabled(true);b.setSessionAllowed(true);b.setBookmarks({key});b.m_earliest=0;b.fetchDue();VERIFY(mock.sent.isEmpty()&&!QFileInfo::exists(path));
    b.observe(sample,false,false);VERIFY(b.m_rows.isEmpty());b.observe(sample,true,false);VERIFY(b.m_rows.contains(key)&&b.m_timer.isActive());
    auto fetch=[&](){b.m_earliest=0;b.m_rows[key].due=0;b.fetchDue();};
    fetch();VERIFY(mock.sent.size()==1);b.fetchDue();VERIFY(mock.sent.size()==1);
    auto q=mock.sent.last();VERIFY(q.url().toString()=="https://api.github.com/repos/test/fixture/releases/latest");
    VERIFY(!q.hasRawHeader("Cookie")&&!q.hasRawHeader("Authorization")&&!q.hasRawHeader("Referer"));
    VERIFY(q.attribute(QNetworkRequest::CookieLoadControlAttribute)==QNetworkRequest::Manual);
    VERIFY(q.attribute(QNetworkRequest::CookieSaveControlAttribute)==QNetworkRequest::Manual);
    VERIFY(q.attribute(QNetworkRequest::AuthenticationReuseAttribute)==QNetworkRequest::Manual);
    VERIFY(q.attribute(QNetworkRequest::RedirectPolicyAttribute)==QNetworkRequest::ManualRedirectPolicy);
    auto release=[](int id){return QString(R"({"draft":false,"prerelease":false,"tag_name":"v%1","id":%1})").arg(id).toUtf8();};
    mock.last->deliver(200,release(1));VERIFY(b.unread(sample).isEmpty()&&b.m_rows[key].value=="1");b.fetchDue();VERIFY(mock.sent.size()==1);
    fetch();mock.last->deliver(200,release(1));VERIFY(b.unread(sample).isEmpty());
    fetch();mock.last->deliver(200,release(2));VERIFY(b.unread(sample).value("label")=="v2");b.markRead(sample);VERIFY(b.unread(sample).isEmpty());
    fetch();mock.last->deliver(302,"");VERIFY(b.m_rows[key].failures==1&&b.m_rows[key].due>QDateTime::currentSecsSinceEpoch()+3600);
    fetch();mock.last->deliver(200,QByteArray(270000,'x'));VERIFY(mock.last->aborted&&b.m_rows[key].value=="2");
    fetch();b.setSessionAllowed(false);VERIFY(mock.last->aborted&&!b.m_reply&&!b.m_timer.isActive()&&!b.mayObserve(sample));
    int count=mock.sent.size();b.m_earliest=0;b.fetchDue();VERIFY(count==mock.sent.size());
    b.setSessionAllowed(true);fetch();mock.last->deliver(404,"");VERIFY(!b.m_rows.contains(key));
    b.observe(sample,true,false);fetch();b.setEnabled(false);VERIFY(mock.last->aborted&&!b.mayObserve(sample)&&!QFileInfo::exists(path)&&!b.m_timer.isActive());
    b.setEnabled(true);b.observe(sample,true,false);fetch();mock.last->deliver(200,release(10));fetch();mock.last->deliver(200,release(11));VERIFY(b.unread(sample).value("label")=="v11");
    BookmarkUpdates restored(path,nullptr,&mock);restored.setEnabled(true);restored.setBookmarks({key});restored.setSessionAllowed(true);VERIFY(restored.unread(sample).value("label")=="v11");
    restored.setBookmarks({});VERIFY(restored.unread(sample).isEmpty()&&!QFileInfo::exists(path));
    // Generic resources have no fetchable API endpoint. Only local digests are retained.
    const QUrl article("https://studio.example.com/articles/design");const auto lk=BookmarkUpdates::localKeyFor(article); VERIFY(lk.startsWith("local:")&&lk.size()==70&&!BookmarkUpdates::endpoint(lk).isValid());
    for(const char*s:{"https://127.0.0.1/post","http://10.1.1.1/post","https://[::1]/","http://wiki.lan/post","http://localhost/","https://mail.example.com/inbox","https://example.com/account/details","https://example.com/a?token=1","https://example.com/post#secret","https://user:pass@example.com/","file:///etc/hosts","https://example.com/checkout","https://one.internal/docs"})VERIFY(BookmarkUpdates::localKeyFor(QUrl(s)).isEmpty());
    VERIFY(BookmarkUpdates::publicResponse({{"Content-Type","text/html; charset=UTF-8"}}));
    VERIFY(!BookmarkUpdates::publicResponse({{"Content-Type","application/pdf"}}));
    VERIFY(!BookmarkUpdates::publicResponse({{"Content-Type","text/html"},{"Cache-Control","private, max-age=3600"}}));
    VERIFY(!BookmarkUpdates::publicResponse({{"Content-Type","text/html"},{"Set-Cookie","redacted"}}));
    VERIFY(!BookmarkUpdates::publicResponse({{"Content-Type","text/html"},{"Vary","Cookie"}}));
    b.setBookmarks({lk});auto networkBefore=mock.sent.size();b.compareLocal(article,"private or unique sample text A",true);VERIFY(b.unread(article).isEmpty());
    b.compareLocal(article,"private or unique sample text B",true);VERIFY(b.unread(article).value("kind")=="page");
    QFile content(path);VERIFY(content.open(QIODevice::ReadOnly));QByteArray disk=content.readAll();VERIFY(!disk.contains("sample text")&&!disk.contains("studio.example.com")&&!disk.contains("/articles/design"));content.close();
    b.setSessionAllowed(false);b.compareLocal(article,"another",true);VERIFY(b.unread(article).isEmpty());b.setSessionAllowed(true);VERIFY(b.unread(article).value("kind")=="page");
    b.compareLocal(article,"private or unique sample text B",true);VERIFY(b.unread(article).isEmpty());
    b.m_earliest=0;b.fetchDue();VERIFY(mock.sent.size()==networkBefore&&!b.m_timer.isActive());
    b.compareLocal(article,{},false);VERIFY(!b.m_local.contains(lk));b.setEnabled(false);b.compareLocal(article,"should not persist",true);VERIFY(!QFileInfo::exists(path));
    b.shutdown();qInfo()<<"PASS allowlist, private session, baseline, meaningful changes, deduplication, persistence, invalid payload, redirect, size limit, backoff, disabled cleanup; external requests: 0";
}};
}
int main(int argc,char**argv){QCoreApplication app(argc,argv);dt::BookmarkUpdatesTest::run();}
