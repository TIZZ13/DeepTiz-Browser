#include "extensionpolicy.h"
#include "updatepolicy.h"
#include "internaldocument.h"
#include "downloadpolicy.h"
#include "filterstream.h"
#include <QBuffer>
#include "adblocker.h"
#include "passwordvault.h"
#include "aiweblifetime.h"
#include "aimemorymerge.h"
#include "aiattachmentpayload.h"
#include "aiattachmentdecode.h"
#include "aiattachmenttransfer.h"
#include "aitextpreview.h"
#include <QSet>
#include "fonts.h"
#include "i18n.h"
#include "settings.h"
#include "stores.h"
#include "theme.h"
#include "util.h"

#include <QApplication>
#include <QDir>
#include <QEventLoop>
#include <QEvent>
#include <QPointer>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>
#include <QDebug>

#include <cstdio>
#include <memory>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { ++failures; std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

static void testPermissionsAndUpdatePolicy()
{
    const QUrl site(QStringLiteral("https://a.example.test/path"));
    QJsonObject manifest{{QStringLiteral("permissions"),QJsonArray{QStringLiteral("storage")}}};
    CHECK(!dt::extensionCanReadTab(manifest,site));
    manifest.insert(QStringLiteral("host_permissions"),QJsonArray{QStringLiteral("https://*.example.test/*")});
    CHECK(dt::extensionHasHost(manifest,site));
    CHECK(dt::extensionCanReadTab(manifest,site));
    CHECK(!dt::extensionHasHost(manifest,QUrl(QStringLiteral("https://other.test/"))));
    CHECK(!dt::extensionCanReadTab(manifest,QUrl(QStringLiteral("deeptiz://settings/"))));
    manifest.insert(QStringLiteral("permissions"),QJsonArray{QStringLiteral("tabs")});
    CHECK(dt::extensionCanReadTab(manifest,QUrl(QStringLiteral("https://other.test/"))));
    CHECK(!dt::extensionCanReadTab(manifest,QUrl(QStringLiteral("deeptiz://settings/"))));
    const auto tag=QStringLiteral("v1.2.11"), name=QStringLiteral("DeepTiz-linux.tar.gz");
    const auto repo=QStringLiteral("https://github.com/TIZZ13/DeepTiz-Browser/releases/download/");
    const QUrl asset(repo+tag+QLatin1Char('/')+name);
    CHECK(dt::allowedReleaseMetadata(QUrl(QStringLiteral("https://api.github.com/repos/TIZZ13/DeepTiz-Browser/releases/latest"))));
    CHECK(!dt::allowedReleaseMetadata(QUrl(QStringLiteral("https://example.test/"))));
    CHECK(dt::allowedReleaseAsset(asset,tag,name));
    CHECK(!dt::allowedReleaseAsset(asset,QStringLiteral("v1.2.12"),name));
    CHECK(!dt::allowedReleaseAsset(asset,tag,QStringLiteral("SHA256SUMS")));
    CHECK(dt::allowedReleaseRedirect(QUrl(QStringLiteral("https://release-assets.githubusercontent.com/asset?token=test")),tag,name));
    CHECK(!dt::allowedReleaseRedirect(QUrl(QStringLiteral("https://example.test/")),tag,name));
    CHECK(!dt::allowedReleaseRedirect(QUrl(QStringLiteral("http://release-assets.githubusercontent.com/asset")),tag,name));
    const QUrl local(QStringLiteral("http://127.0.0.1:12345/release"));
    CHECK(dt::allowedReleaseMetadata(local,local));
    CHECK(dt::allowedReleaseAsset(local.resolved(QUrl(QStringLiteral("/example"))),tag,name,local));
    CHECK(!dt::allowedReleaseAsset(QUrl(QStringLiteral("http://127.0.0.1:12346/example")),tag,name,local));
    const QByteArray h(64,'a');const QByteArray line=h+"  "+name.toLatin1()+"\n";
    CHECK(dt::releaseDigest(line,name)==QString::fromLatin1(h));
    CHECK(dt::releaseDigest(line+line,name).isEmpty());
    CHECK(dt::releaseDigest(h+"  another/"+name.toLatin1()+"\n",name).isEmpty());
    CHECK(dt::releaseDigest(h+" *"+name.toLatin1()+"\n",name)==QString::fromLatin1(h));
}
static void testAuditPolicies()
{
    for (const QString& host : dt::internalPageHosts())
        for (const QString& tail : {QString(), QStringLiteral("/"), QStringLiteral("/index.html?q=1#test")})
            CHECK(dt::isPrivilegedDocument(QUrl(QStringLiteral("deeptiz://")+host+tail)));
    for (const char* url : {"https://example.test/", "deeptiz://ext/", "deeptiz://assets/",
                            "deeptiz://settings:123/", "deeptiz://settings/assets/common.js", "about:blank"})
        CHECK(!dt::isPrivilegedDocument(QUrl(QString::fromLatin1(url))));
    const QString ext=QStringLiteral("abcdefghijklmnopabcdefghijklmnop");
    CHECK(dt::isOwnExtensionDocument(QUrl(QStringLiteral("deeptiz://")+ext+QStringLiteral("/popup.html")),ext));
    CHECK(!dt::isOwnExtensionDocument(QUrl(QStringLiteral("https://example.test/")),ext));
    CHECK(!dt::isOwnExtensionDocument(QUrl(QStringLiteral("deeptiz://settings/")),ext));
    CHECK(dt::mayReadBuiltInResource(QUrl()));
    CHECK(dt::mayReadBuiltInResource(QUrl(QStringLiteral("deeptiz://newtab/"))));
    CHECK(!dt::mayReadBuiltInResource(QUrl(QStringLiteral("https://example.test/"))));
    CHECK(!dt::mayReadBuiltInResource(QUrl(QStringLiteral("deeptiz://")+ext)));
    const QString label=QStringLiteral("Тест: 2 < 3 & 4 > 1, кавычки \" и Юникод \u2028\u2029");
    const QByteArray orig=QJsonDocument(QJsonObject{{QStringLiteral("label"), label}}).toJson(QJsonDocument::Compact);
    const QByteArray escaped=dt::jsonForInlineScript(orig);
    CHECK(!escaped.contains('<') && !escaped.contains('>') && !escaped.contains('&'));
    CHECK(QJsonDocument::fromJson(escaped).object().value(QStringLiteral("label")).toString()==label);
    for (int state=-1; state<=5; ++state) {
        CHECK(dt::hasOpenableScanVerdict(false,state));
        CHECK(dt::hasOpenableScanVerdict(true,state)==(state>=2 && state<=4));
    }
}

static void testFilterUpdateStream()
{
    QTemporaryDir tmp;
    CHECK(tmp.isValid());
    const QString path=tmp.filePath(QStringLiteral("test-list"));
    const QByteArray body=QByteArrayLiteral("! synthetic filter list\n||example.test^\n").repeated(6000);
    auto stored=[&] { QFile f(path); return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray(); };
    {
        dt::FilterStream sink(path, body.size());
        for (auto block : {body.left(115),body.mid(115,70000),body.mid(70115)}) {
            QBuffer part(&block); CHECK(part.open(QIODevice::ReadOnly)); CHECK(sink.drain(part));
        }
        CHECK(sink.finish(true)); CHECK(stored()==body);
    }
    for (const int mode : {0,1,2}) {
        QByteArray b=mode==0?QByteArray(512,'s'):QByteArray(120000,'x');
        QBuffer source(&b); CHECK(source.open(QIODevice::ReadOnly));
        { dt::FilterStream sink(path,mode==1?119999:120000);
          CHECK(sink.drain(source)==(mode!=1));
          CHECK(!sink.finish(mode!=2)); }
        CHECK(stored()==body);
    }
}

static void testAiBoundedTextPreview()
{
    auto check = [](const QByteArray& b) {
        QString expected = QString::fromUtf8(b);
        if (expected.contains(QChar::ReplacementCharacter)) expected.clear();
        if (expected.size() > 6000)
            expected = expected.left(6000) + QStringLiteral("\n…[текст файла сокращён]");
        CHECK(dt::aiKnownTextPreview(b) == expected);
    };
    for (const qsizetype n : {0, 1, 5999, 6000, 6001, 18010, 18012, 18013, 18014, 24000}) {
        for (const QByteArray& cp : {QByteArray("a"), QByteArray("Я"), QByteArray("界"), QByteArray("🙂")}) {
            const QByteArray text = cp.repeated(n);
            check(text); check(QByteArray("\xEF\xBB\xBF") + text);
            check(text + '\0' + "z"); check(text + QByteArray("\xf0\x9f\x99",3));
            check(text + QByteArray("\xEF\xBF\xBD",3));
            check(text + QByteArray("\xEF\xBF\xBF",3)); // valid Unicode noncharacter
        }
    }
    check(QByteArray(5999,'x') + QByteArray("🙂").repeated(5000));
    // Exercise every possible crossing at the bounded decode window.
    for (int pad=0; pad<8; ++pad)
        check(QByteArray(pad,'x')+QByteArray("🙂界").repeated(5000));
}

static void testAttachmentChunking()
{
    auto check=[&](const QString& s){
        CHECK(dt::decodeAiAttachment(QStringView(s))==QByteArray::fromBase64(s.toLatin1()));
    };
    for(int n:{0,1,2,3,1024,49150,49151,49152,49153,49154,65535,65536,65537,120001}) {
        QByteArray bytes(n,Qt::Uninitialized);
        for(int i=0;i<n;++i)bytes[i]=char((i*37+i/11)%256);
        const QByteArray b=bytes.toBase64();const QString s=QString::fromLatin1(b);
        check(s);check(s+"\n");check(s.left(s.size()-1));
        if(s.size()>65540) {
            for(int pos:{0,65534,65535,65536,65537,int(s.size()-1)}) {
                for(QChar c:{QChar(' '),QChar('='),QChar(0),QChar(0x0416),QChar('?')}) {
                    auto invalid=s;invalid[pos]=c;check(invalid);
                }
            }
        }
        const QString templ=QStringLiteral("prefix __ARGS__ suffix");
        const QString name=QStringLiteral("тест\"");const QString mime=QStringLiteral("application/octet-stream");
        QJsonArray args{name,mime,QString::fromLatin1(b)};
        QString want=templ;want.replace(QStringLiteral("__ARGS__"),QString::fromUtf8(QJsonDocument(args).toJson(QJsonDocument::Compact)));
        CHECK(dt::composeAiAttachmentScript(templ,name,mime,bytes)==want);
    }
}
static void testGenericRuleIndex()
{
    QStringList ls;
    for(int i=0;i<2400;++i) {
        ls.append(QStringLiteral("/ads-%1/*.js$script,third-party").arg(i));
        ls.append(QStringLiteral("@@/ads-%1/allow*$script").arg(i));
        ls.append(QStringLiteral("/tracking-%1.gif$image,domain=example.test|~except.example.test").arg(i));
    }
    ls.append(QStringLiteral("/[0-9]+foobar/$script"));
    ls.append(QStringLiteral("@@/foo[0-9]+bar/$script"));
    ls.append(QStringLiteral("ab$third-party"));
    ls.append(QStringLiteral("@@zz"));
    ls.append(QStringLiteral("кириллица*$image"));
    const auto rules=AdBlocker::parseRules(ls);
    for(const int type:{1,2,4,0x100})for(bool third:{false,true}) {
        for(int i=0;i<600;++i) {
            const QString u=i%3==0?QStringLiteral("https://cdn.example.test/ads-%1/allow.js").arg(i)
                             :i%3==1?QStringLiteral("https://cdn.example.test/ads-%1/x.js").arg(i)
                             :QStringLiteral("https://cdn.example.test/tracking-%1.gif").arg(i);
            const auto match=[&](const FilterRule&r){return r.matches(u,QStringLiteral("cdn.example.test"),third,type,{QStringLiteral("example.test"),QStringLiteral("test")});};
            const auto linear=[&](const QVector<FilterRule>& rs)->const FilterRule*{
                for(const auto&r:rs)if(match(r))return &r;return nullptr;
            };
            CHECK(rules->blockIndex.firstMatch(rules->genericBlocks,QStringView(u),match)==linear(rules->genericBlocks));
            CHECK(rules->exceptionIndex.firstMatch(rules->genericExceptions,QStringView(u),match)==linear(rules->genericExceptions));
        }
    }
    for(const QString& u:{QStringLiteral("foo1bar"),QStringLiteral("42foobar"),QStringLiteral("https://example.test/кириллица.jpg"),QStringLiteral("ab"),QStringLiteral("zz"),QString(20000,QLatin1Char('a'))}) {
        const auto match=[&](const FilterRule&r){return r.matches(u,QStringLiteral("example.test"),true,1,{QStringLiteral("example.test")});};
        const auto linear=[&](const QVector<FilterRule>& rs)->const FilterRule*{for(const auto&r:rs)if(match(r))return &r;return nullptr;};
        CHECK(rules->blockIndex.firstMatch(rules->genericBlocks,QStringView(u),match)==linear(rules->genericBlocks));
        CHECK(rules->exceptionIndex.firstMatch(rules->genericExceptions,QStringView(u),match)==linear(rules->genericExceptions));
    }
}

static void testAttachmentTransfer()
{
    dt::AiAttachmentTransfer transfer;
    CHECK(transfer.begin("x","text/plain",0).isEmpty());
    CHECK(transfer.begin("x","text/plain",dt::AiAttachmentTransfer::maxBytes+1).isEmpty());
    QByteArray raw(2*dt::AiAttachmentTransfer::chunkBytes+7,Qt::Uninitialized);
    for(qsizetype i=0;i<raw.size();++i)raw[i]=char(i%251);
    auto id=transfer.begin(QStringLiteral("тест.txt"),QStringLiteral("text/plain"),raw.size());
    CHECK(!id.isEmpty());CHECK(!transfer.complete());
    CHECK(!transfer.append(QStringLiteral("wrong"),QStringLiteral("AAAA")));
    for(qsizetype pos=0;pos<raw.size();pos+=dt::AiAttachmentTransfer::chunkBytes){
        const QString b=QString::fromLatin1(raw.mid(pos,dt::AiAttachmentTransfer::chunkBytes).toBase64());
        CHECK(transfer.append(id,QStringView(b)));
    }
    CHECK(transfer.complete());CHECK(transfer.name()==QStringLiteral("тест.txt"));CHECK(transfer.mime()==QStringLiteral("text/plain"));
    CHECK(transfer.take()==raw);CHECK(!transfer.owns(id));
    id=transfer.begin("x","text/plain",4);
    CHECK(!transfer.append(id,QStringLiteral("AAAA")));CHECK(!transfer.owns(id));
    id=transfer.begin("x","text/plain",1);
    CHECK(!transfer.append(id,QStringLiteral("A!A=")));CHECK(!transfer.owns(id));
    id=transfer.begin("x","text/plain",1);
    auto fresh=transfer.begin("y","text/plain",1);CHECK(!transfer.append(id,QStringLiteral("YQ==")));
    CHECK(transfer.append(fresh,QStringLiteral("YQ==")));CHECK(transfer.complete());CHECK(transfer.take()=="a");
}

static void testAiWebContextLifetime()
{
    for (int cycle = 0; cycle < 30; ++cycle) {
        auto* owner = new QObject;
        auto* profile = new QObject(owner);
        auto* page = new QObject(profile);
        QPointer<QObject> profileGuard(profile);
        QPointer<QObject> pageGuard(page);
        struct DestructionState { bool pageDestroyed = false; bool profileDestroyed = false; };
        const auto state = std::make_shared<DestructionState>();
        QObject::connect(page, &QObject::destroyed, [state, profileGuard]() {
            CHECK(!profileGuard.isNull());
            state->pageDestroyed = true;
        });
        QObject::connect(profile, &QObject::destroyed, [state]() {
            CHECK(state->pageDestroyed);
            state->profileDestroyed = true;
        });
        dt::retireAiWebContext(page, profile);
        delete owner;
        CHECK(!profileGuard.isNull());
        CHECK(!pageGuard.isNull());
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        CHECK(state->pageDestroyed && state->profileDestroyed);
        CHECK(pageGuard.isNull() && profileGuard.isNull());
    }
    QPointer<QObject> loneProfile(new QObject);
    dt::retireAiWebContext(nullptr, loneProfile.data());
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    CHECK(loneProfile.isNull());
    QPointer<QObject> lonePage(new QObject);
    dt::retireAiWebContext(lonePage.data(), nullptr);
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    CHECK(lonePage.isNull());
    dt::retireAiWebContext(nullptr, nullptr);
}

static void testAiMemoryMerge()
{
    const auto turn = [](qint64 time, const QString& q, const QString& a) {
        return QJsonObject{{QStringLiteral("t"), time}, {QStringLiteral("u"), q}, {QStringLiteral("a"), a}};
    };
    const auto a = turn(1, QStringLiteral("первый"), QStringLiteral("ответ"));
    const auto b = turn(2, QStringLiteral("a|b"), QStringLiteral("c"));
    const auto c = turn(2, QStringLiteral("a"), QStringLiteral("b|c"));
    const auto d = turn(2, QStringLiteral("😀"), QStringLiteral("другой"));
    const QJsonArray merged = dt::mergeAiMemoryTurns(QJsonArray{a, b}, QJsonArray{a, c, d, b, d, false});
    CHECK(merged == (QJsonArray{a, b, c, d}));
    QJsonArray many;
    for (int i = 0; i < 2000; ++i) many.append(turn(i, QString::number(i), QString(1024, QLatin1Char('x'))));
    CHECK(dt::mergeAiMemoryTurns(many, many) == many);
}

static void testCompactDomains()
{
    dt::CompactDomainSet domains;
    QSet<QString> expected;
    for (int i = 0; i < 20000; ++i) {
        const QString host = QStringLiteral("sub-%1.example.test").arg(i);
        domains.insert(host);
        expected.insert(host);
        if (i % 7 == 0) domains.insert(host);
    }
    domains.insert(QStringLiteral("x_y.example.test"));
    expected.insert(QStringLiteral("x_y.example.test"));
    domains.finalize();
    domains.finalize();
    CHECK(domains.size() == expected.size());
    for (const QString& host : expected) CHECK(domains.contains(host));
    CHECK(!domains.contains(QStringLiteral("unknown.example.test")));
    CHECK(!domains.contains(QStringLiteral("SUB-1.example.test")));
    QString embedded = QStringLiteral("sub-1.example.test");
    embedded += QChar(0);
    embedded += QStringLiteral("suffix");
    CHECK(!domains.contains(embedded));
    const auto rules = AdBlocker::parseRules({QStringLiteral("0.0.0.0 ads.example.test"),
        QStringLiteral("||ads.example.test^"), QStringLiteral("@@||allow.example.test^"),
        QStringLiteral("other.example.test")});
    CHECK(rules->ruleCount == 4);
    CHECK(rules->blockDomains.size() == 2);
    CHECK(rules->allowDomains.size() == 1);
    CHECK(rules->blockDomains.contains(QStringLiteral("ads.example.test")));
    CHECK(rules->allowDomains.contains(QStringLiteral("allow.example.test")));
}

static void testStreamingFilters()
{
    QTemporaryDir dir;
    CHECK(dir.isValid());
    const QString a = dir.filePath(QStringLiteral("a.txt"));
    const QString b = dir.filePath(QStringLiteral("b.txt"));
    const QString c = dir.filePath(QStringLiteral("c.txt"));
    { QFile f(a); CHECK(f.open(QIODevice::WriteOnly)); f.write("\xEF\xBB\xBF! comment\r\n||one.example^\r\n\r\n0.0.0.0 two.example\r\n"); }
    { QFile f(b); CHECK(f.open(QIODevice::WriteOnly)); f.write("\xEF\xBB\xBF@@||one.example^\n||two.example^$script\n/advert[0-9]+/$image\n"); }
    { QFile f(c); CHECK(f.open(QIODevice::WriteOnly)); QByteArray data;
      data.append(char(0xff)); data.append(char(0xfe));
      const QByteArray text("||four.example^\r\n");
      for (char ch : text) { data.append(ch); data.append(char(0)); }
      f.write(data); }
    const QString custom = QStringLiteral("  \n||three.example^\n@@||two.example^$image\n");
    const auto streamed = AdBlocker::parseRuleFiles({a, dir.filePath(QStringLiteral("missing.txt")), b, c}, custom);
    const auto listed = AdBlocker::parseRules({QStringLiteral("||one.example^"), QStringLiteral("0.0.0.0 two.example"),
        QStringLiteral("@@||one.example^"), QStringLiteral("||two.example^$script"),
        QStringLiteral("/advert[0-9]+/$image"), QStringLiteral("||four.example^"), QStringLiteral("||three.example^"),
        QStringLiteral("@@||two.example^$image")});
    CHECK(streamed->ruleCount == listed->ruleCount);
    CHECK(streamed->blockDomains.size() == listed->blockDomains.size());
    CHECK(streamed->allowDomains.size() == listed->allowDomains.size());
    for (const QString& d : {QStringLiteral("one.example"), QStringLiteral("two.example"), QStringLiteral("three.example"), QStringLiteral("four.example")}) {
        CHECK(streamed->blockDomains.contains(d) == listed->blockDomains.contains(d));
        CHECK(streamed->allowDomains.contains(d) == listed->allowDomains.contains(d));
    }
    CHECK(streamed->domainRules.size() == listed->domainRules.size());
    CHECK(streamed->genericBlocks.size() == listed->genericBlocks.size());
    CHECK(streamed->genericExceptions.size() == listed->genericExceptions.size());
}

static void testAiAttachmentPayload()
{
    const QString source = QStringLiteral("prefix var a = __ARGS__; suffix");
    const QString name = QStringLiteral("тест \"😀\\.png\n");
    const QString mime = QStringLiteral("image/png");
    QByteArray bytes;
    for (int i = 0; i < 4096; ++i) bytes.append(char(i & 255));
    for (const QByteArray& data : { QByteArray(), QByteArray("a"), QByteArray("ab"), bytes }) {
        const QJsonArray args{name, mime, QString::fromLatin1(data.toBase64())};
        QString expected = source;
        expected.replace(QStringLiteral("__ARGS__"), QString::fromUtf8(QJsonDocument(args).toJson(QJsonDocument::Compact)));
        CHECK(dt::composeAiAttachmentScript(source, name, mime, data) == expected);
    }
}

static void testPasswordVault()
{
    using namespace dt;
    CHECK(passwordOrigin(QUrl(QStringLiteral("https://example.test/login?a=1"))) == QStringLiteral("https://example.test"));
    CHECK(passwordOrigin(QUrl(QStringLiteral("https://example.test:443/login"))) == QStringLiteral("https://example.test"));
    CHECK(passwordOrigin(QUrl(QStringLiteral("https://example.test:8443/login"))) == QStringLiteral("https://example.test:8443"));
    CHECK(passwordOrigin(QUrl(QStringLiteral("http://example.test/login"))).isEmpty());
    CHECK(passwordOrigin(QUrl(QStringLiteral("https://example.test@evil.test/login"))).isEmpty());
    CHECK(passwordOrigin(QUrl(QStringLiteral("file:///tmp/login.html"))).isEmpty());
    QList<SavedLogin> input{{QStringLiteral("https://example.test"), QStringLiteral("fixture@example.test"), QStringLiteral("fake-\"😀-password")}};
    CHECK(validLogin(input.first()));
    QList<SavedLogin> output;
    CHECK(decodeLogins(encodeLogins(input),output));
    CHECK(output.size()==1 && output.first().origin==input.first().origin && output.first().user==input.first().user && output.first().password==input.first().password);
    CHECK(!decodeLogins(QByteArrayLiteral("[{\"origin\":\"http://example.test\",\"user\":\"a\",\"password\":\"b\"}]"),output));
    CHECK(!decodeLogins(QByteArrayLiteral("invalid"),output));
}
static void testUtil()
{
    bool changed = false;
    const QUrl u = dt::stripTrackingParams(QUrl(QStringLiteral("https://example.com/a?utm_source=x&id=42&fbclid=abc&gclid=z")), &changed);
    CHECK(changed);
    CHECK(!u.toString().contains(QStringLiteral("utm_source")));
    CHECK(!dt::isCaptchaOrChallengeUrl(QUrl(QStringLiteral("https://example.com/search?q=test"))));
    CHECK(dt::isCaptchaOrChallengeUrl(QUrl(QStringLiteral("https://www.google.com/recaptcha/api.js"))));
    CHECK(dt::isCaptchaOrChallengeUrl(QUrl(QStringLiteral("https://challenges.cloudflare.com/turnstile/v0/api.js"))));
    CHECK(dt::isCaptchaOrChallengeUrl(QUrl(QStringLiteral("https://yandex.ru/showcaptcha"))));
    CHECK(dt::isCaptchaOrChallengeUrl(QUrl(QStringLiteral("https://example.com/sorry/"))));
    CHECK(!u.toString().contains(QStringLiteral("fbclid")));
    CHECK(u.toString().contains(QStringLiteral("id=42")));
    CHECK(!dt::hasTrackingParams(u));
    const QUrl encoded(QStringLiteral("https://example.test/a?token=A%252FB&next=https%3A%2F%2Ffoo.com%2F%3Fa%3D1%26b%3D2&state=%2520&x=%2B&x=+&&u%74m_source=t#frag"));
    bool encodedChanged = false;
    const QUrl safe = dt::stripTrackingParams(encoded, &encodedChanged);
    CHECK(encodedChanged);
    CHECK(safe.toEncoded() == QByteArrayLiteral("https://example.test/a?token=A%252FB&next=https%3A%2F%2Ffoo.com%2F%3Fa%3D1%26b%3D2&state=%2520&x=%2B&x=+&#frag"));
    CHECK(!dt::hasTrackingParams(safe));
    bool unchanged = true;
    CHECK(dt::stripTrackingParams(safe, &unchanged) == safe);
    CHECK(!unchanged);
    const QUrl trackingOnly(QStringLiteral("https://example.test/?utm_source=x"));
    CHECK(!dt::stripTrackingParams(trackingOnly).hasQuery());
    CHECK(dt::baseDomain(QStringLiteral("sub.example.co.uk")) == QStringLiteral("example.co.uk"));
    CHECK(dt::isLocalHost(QStringLiteral("localhost")));
    CHECK(dt::isIpHost(QStringLiteral("127.0.0.1")));
    CHECK(dt::isLocalPageOrigin(QUrl(QStringLiteral("file:///home/user/BodycamWeb/index.html"))));
    CHECK(dt::isLocalPageOrigin(QUrl(QStringLiteral("http://127.0.0.1:8123/"))));
    CHECK(dt::isLocalPageOrigin(QUrl(QStringLiteral("http://localhost:3000/game"))));
    CHECK(dt::isLocalPageOrigin(QUrl(QStringLiteral("deeptiz://settings"))));
    CHECK(!dt::isLocalPageOrigin(QUrl(QStringLiteral("https://example.com/"))));
    CHECK(!dt::isLocalPageOrigin(QUrl(QStringLiteral("http://192.168.1.50/"))));
    CHECK(dt::defaultChromeUa(QStringLiteral("140.0.0.0")).contains(QStringLiteral("Chrome/140.0.0.0")));
    CHECK(dt::totalMemoryMb() > 0);
    CHECK(dt::availableMemoryMb() > 0);
    CHECK(dt::memoryTier(2048) == 3);
    CHECK(dt::memoryTier(2560) == 3);
    CHECK(dt::memoryTier(3000) == 2);
    CHECK(dt::memoryTier(4096) == 2);
    CHECK(dt::memoryTier(8192) == 1);
    CHECK(dt::memoryTier(32768) == 0);
    CHECK(dt::memoryTier(0) == 0);
    CHECK(dt::prettyUrl(QUrl(QStringLiteral("https://www.example.com/path"))).contains(QStringLiteral("example.com/path")));
}

static void testI18n()
{
    I18n::ensureLoaded();
    CHECK(I18n::defaultLanguage() == QStringLiteral("en"));
    CHECK(I18n::codes().size() >= 28);
    CHECK(I18n::codes().contains(QStringLiteral("en")));
    CHECK(I18n::codes().contains(QStringLiteral("ru")));
    CHECK(I18n::codes().contains(QStringLiteral("kk")));
    CHECK(I18n::codes().contains(QStringLiteral("be")));
    CHECK(I18n::codes().contains(QStringLiteral("pt")));
    CHECK(I18n::codes().contains(QStringLiteral("de")));
    I18n::setLanguage(QStringLiteral("en"));
    CHECK(I18n::t(QStringLiteral("Настройки")) == QStringLiteral("Settings"));
    CHECK(!I18n::t(QStringLiteral("Фокус · 25 мин")).isEmpty());
    I18n::setLanguage(QStringLiteral("de"));
    CHECK(I18n::t(QStringLiteral("Настройки")) == QStringLiteral("Einstellungen"));
    CHECK(I18n::t(QStringLiteral("История")) == QStringLiteral("Verlauf"));
    I18n::setLanguage(QStringLiteral("ru"));
    CHECK(I18n::t(QStringLiteral("Настройки")) == QStringLiteral("Настройки"));
    I18n::setLanguage(QStringLiteral("unknown-lang"));
    CHECK(I18n::language() == QStringLiteral("en"));
    for (const QString& code : I18n::codes()) {
        CHECK(I18n::isLanguage(code));
        CHECK(!I18n::nativeName(code).isEmpty());
    }
}

static void testBookmarks()
{
    BookmarkStore store;
    store.load();
    const int base = store.all().size();
    const QString folder = store.addFolder(QStringLiteral("Работа"));
    CHECK(!folder.isEmpty());
    const QString sub = store.addFolder(QStringLiteral("Проекты"), folder);
    CHECK(!sub.isEmpty());
    const QString b1 = store.addBookmark(QStringLiteral("https://example.com/"), QStringLiteral("Example"), folder);
    const QString b2 = store.addBookmark(QStringLiteral("https://example.org/"), QStringLiteral("Org"), sub);
    CHECK(!b1.isEmpty() && !b2.isEmpty());
    CHECK(store.children(folder).size() == 2);
    CHECK(store.children(sub).size() == 1);
    CHECK(store.isDescendant(folder, sub));
    CHECK(store.renameItem(sub, QStringLiteral("Проекты 2")));
    CHECK(store.findById(sub).title == QStringLiteral("Проекты 2"));

    const QString sep = store.addSeparatorNear(b1, true);
    CHECK(!sep.isEmpty());
    CHECK(store.findById(sep).parentId == folder);
    CHECK(store.reorderItem(b2, folder, b1));

    // Нельзя переместить папку внутрь своего потомка.
    CHECK(!store.moveItem(folder, sub));
    CHECK(!store.moveItem(folder, folder));

    // Перемещение закладки в корень.
    CHECK(store.moveItem(b2, QString()));
    CHECK(store.findById(b2).parentId.isEmpty());

    // Рекурсивное удаление папки.
    const int before = store.all().size();
    CHECK(store.removeItem(folder));
    CHECK(store.findById(sub).id.isEmpty());
    CHECK(store.findById(b1).id.isEmpty());
    CHECK(store.all().size() <= before);
    CHECK(store.findById(b2).id == b2);

    // toggle/contains/remove
    const QString turl = QStringLiteral("https://toggle.example/");
    CHECK(store.toggle(turl, QStringLiteral("Toggle")));
    CHECK(store.contains(turl));
    CHECK(!store.toggle(turl, QStringLiteral("Toggle")));
    CHECK(!store.contains(turl));
    CHECK(store.all().size() >= base);
}

static void testBookmarkPortability()
{
    BookmarkStore src;
    const QString folder = src.addFolder(QStringLiteral("Docs"));
    const QString sub = src.addFolder(QStringLiteral("Nested"), folder);
    src.addBookmark(QStringLiteral("https://example.com/a"), QStringLiteral("A & B"), folder);
    src.addBookmark(QStringLiteral("https://example.com/b"), QStringLiteral("B"), sub);
    src.addSeparatorNear(src.addBookmark(QStringLiteral("https://example.com/c"), QStringLiteral("C")), true);

    const QString html = src.exportNetscapeHtml();
    CHECK(html.contains(QStringLiteral("<!DOCTYPE NETSCAPE-Bookmark-file-1>")));
    CHECK(html.contains(QStringLiteral("HREF=\"https://example.com/a\"")));
    BookmarkStore dst;
    const int n = dst.importNetscapeHtml(html);
    CHECK(n >= 3);
    CHECK(dst.contains(QStringLiteral("https://example.com/a")));
    bool foundNested = false;
    QString nestedParent;
    for (const Bookmark& b : dst.all()) if (b.title == QStringLiteral("Nested")) nestedParent = b.id;
    for (const Bookmark& b : dst.all()) if (b.title == QStringLiteral("B") && !nestedParent.isEmpty() && b.parentId == nestedParent) foundNested = true;
    CHECK(foundNested);

    const QByteArray json = src.exportJson();
    BookmarkStore dst2;
    const int n2 = dst2.importJson(json);
    CHECK(n2 >= 4);
    CHECK(dst2.contains(QStringLiteral("https://example.com/b")));
    int folders = 0;
    for (const Bookmark& b : dst2.all()) if (b.type == BookmarkStore::TypeFolder) ++folders;
    CHECK(folders >= 2);
}

static void testSettings()
{
    Settings s;
    s.setValue(QStringLiteral("language"), QStringLiteral("de"));
    s.setValue(QStringLiteral("wheelSensitivity"), 9999);
    CHECK(s.str(QStringLiteral("language")) == QStringLiteral("de"));
    CHECK(s.num(QStringLiteral("wheelSensitivity")) == 300);
    s.setValue(QStringLiteral("wheelSensitivity"), 1);
    CHECK(s.num(QStringLiteral("wheelSensitivity")) == 25);
    s.setValue(QStringLiteral("language"), QStringLiteral("xx-invalid"));
    CHECK(s.str(QStringLiteral("language")) == QStringLiteral("en"));
    s.setValue(QStringLiteral("language"), QStringLiteral("kk"));
    s.setValue(QStringLiteral("uiFont"), QStringLiteral("terraria"));
    s.setValue(QStringLiteral("newTabWidgetStyle"), QStringLiteral("nonsense"));
    CHECK(s.str(QStringLiteral("newTabWidgetStyle")) == QStringLiteral("deep"));
    s.saveNow();
    const QVariantMap disk = Settings::peek();
    CHECK(disk.value(QStringLiteral("language")).toString() == QStringLiteral("kk"));
    CHECK(disk.value(QStringLiteral("uiFont")).toString() == QStringLiteral("caveat"));
    CHECK(Settings::requiresRestart(QStringLiteral("proxyMode")));
    CHECK(!Settings::requiresRestart(QStringLiteral("language")));
}

static void writeRawSettings(const QVariantMap& values)
{
    QDir().mkpath(dt::configDir());
    QFile f(dt::configDir() + QStringLiteral("/settings.json"));
    CHECK(f.open(QIODevice::WriteOnly));
    f.write(QJsonDocument(QJsonObject::fromVariantMap(values)).toJson());
    f.close();
}

static void testRetiredFontMigration()
{
    const QList<QPair<QString, QString>> migrations = {
        { QStringLiteral("terraria"), QStringLiteral("caveat") },
        { QStringLiteral("minecraft"), QStringLiteral("pixelify") }
    };
    for (const auto& pair : migrations) {
        writeRawSettings({
            { QStringLiteral("uiFont"), pair.first },
            { QStringLiteral("language"), QStringLiteral("kk") },
            { QStringLiteral("verticalTabs"), true },
            { QStringLiteral("verticalTabsWidth"), 267 },
            { QStringLiteral("newTabWallpaper"), QStringLiteral("ocean") }
        });
        Settings restored;
        CHECK(restored.str(QStringLiteral("uiFont")) == pair.second);
        CHECK(restored.str(QStringLiteral("language")) == QStringLiteral("kk"));
        CHECK(restored.flag(QStringLiteral("verticalTabs")));
        CHECK(restored.num(QStringLiteral("verticalTabsWidth")) == 267);
        CHECK(restored.str(QStringLiteral("newTabWallpaper")) == QStringLiteral("ocean"));
        restored.saveNow();
        CHECK(Settings::peek().value(QStringLiteral("uiFont")).toString() == pair.second);
        CHECK(Settings::peek().value(QStringLiteral("language")).toString() == QStringLiteral("kk"));
        CHECK(Fonts::normalizeId(pair.first) == pair.second);
        CHECK(Fonts::family(pair.first) == Fonts::family(pair.second));
        CHECK(Fonts::webFontData(pair.first) == Fonts::webFontData(pair.second));
        CHECK(!Fonts::webFontData(pair.second).isEmpty());
    }
}

static void testPrivacyPresets()
{
    const QString path = dt::configDir() + QStringLiteral("/settings.json");
    QFile::remove(path);

    Settings s;
    CHECK(s.str(QStringLiteral("privacyPreset")) == QStringLiteral("standard"));

    s.applyPrivacyPreset(QStringLiteral("strict"));
    CHECK(s.str(QStringLiteral("privacyPreset")) == QStringLiteral("strict"));
    CHECK(s.flag(QStringLiteral("blockPopups")));
    CHECK(!s.flag(QStringLiteral("dnsPrefetch")));
    s.saveNow();
    {
        Settings reloaded;
        CHECK(reloaded.str(QStringLiteral("privacyPreset")) == QStringLiteral("strict"));
        CHECK(reloaded.flag(QStringLiteral("blockPopups")));
        CHECK(!reloaded.flag(QStringLiteral("dnsPrefetch")));
    }

    s.setValue(QStringLiteral("blockPopups"), false);
    CHECK(s.str(QStringLiteral("privacyPreset")) == QStringLiteral("custom"));
    s.setValue(QStringLiteral("dnsPrefetch"), true);
    CHECK(s.str(QStringLiteral("privacyPreset")) == QStringLiteral("standard"));

    s.applyPrivacyPreset(QStringLiteral("maximum"));
    CHECK(s.str(QStringLiteral("privacyPreset")) == QStringLiteral("maximum"));
    CHECK(s.flag(QStringLiteral("blockThirdPartyRequests")));
    CHECK(s.flag(QStringLiteral("clearOnExit")));
    s.applyPrivacyPreset(QStringLiteral("bogus"));
    CHECK(s.str(QStringLiteral("privacyPreset")) == QStringLiteral("maximum"));

    // Migration from older settings without privacyPreset.
    QVariantMap old = Settings::defaults();
    old.remove(QStringLiteral("privacyPreset"));
    old[QStringLiteral("blockPopups")] = true;
    old[QStringLiteral("dnsPrefetch")] = false;
    writeRawSettings(old);
    {
        Settings migrated;
        CHECK(migrated.str(QStringLiteral("privacyPreset")) == QStringLiteral("strict"));
    }

    // Invalid stored preset is re-detected from actual privacy flags.
    QVariantMap invalid = Settings::defaults();
    invalid[QStringLiteral("privacyPreset")] = QStringLiteral("nonsense");
    invalid[QStringLiteral("blockPopups")] = true;
    invalid[QStringLiteral("dnsPrefetch")] = false;
    invalid[QStringLiteral("blockThirdPartyRequests")] = true;
    invalid[QStringLiteral("clearOnExit")] = true;
    writeRawSettings(invalid);
    {
        Settings repaired;
        CHECK(repaired.str(QStringLiteral("privacyPreset")) == QStringLiteral("maximum"));
    }

    // Stored preset that no longer matches the flags becomes custom.
    QVariantMap mismatched = Settings::defaults();
    mismatched[QStringLiteral("privacyPreset")] = QStringLiteral("standard");
    mismatched[QStringLiteral("blockPopups")] = true;
    mismatched[QStringLiteral("dnsPrefetch")] = false;
    writeRawSettings(mismatched);
    {
        Settings custom;
        CHECK(custom.str(QStringLiteral("privacyPreset")) == QStringLiteral("custom"));
    }
}

static void testOnboardingAndDohMigration()
{
    const QString path = dt::configDir() + QStringLiteral("/settings.json");
    QFile::remove(path);

    {
        Settings fresh;
        CHECK(!fresh.flag(QStringLiteral("setupDone")));
        CHECK(fresh.str(QStringLiteral("dohProvider")) == QStringLiteral("automatic"));
        CHECK(fresh.str(QStringLiteral("dohUrl")).isEmpty());
        CHECK(fresh.flag(QStringLiteral("dohAutomaticMigrationDone")));
        fresh.setValue(QStringLiteral("dohProvider"), QStringLiteral("bogus"));
        CHECK(fresh.str(QStringLiteral("dohProvider")) == QStringLiteral("automatic"));
    }

    // Old profile: no setupDone, fixed cloudflare DoH and old migration marker.
    QVariantMap old = Settings::defaults();
    old.remove(QStringLiteral("setupDone"));
    old.remove(QStringLiteral("dohAutomaticMigrationDone"));
    old.remove(QStringLiteral("dohCloudflareMigrationDone"));
    old[QStringLiteral("onboardingDone")] = true;
    old[QStringLiteral("language")] = QStringLiteral("ru");
    old[QStringLiteral("dohProvider")] = QStringLiteral("cloudflare");
    old[QStringLiteral("dohUrl")] = QStringLiteral("https://1.1.1.1/dns-query");
    writeRawSettings(old);
    {
        Settings migrated;
        CHECK(migrated.flag(QStringLiteral("setupDone")));
        CHECK(migrated.str(QStringLiteral("dohProvider")) == QStringLiteral("automatic"));
        CHECK(migrated.str(QStringLiteral("dohUrl")).isEmpty());
    }

    // Explicit Mullvad choice must survive the automatic default migration.
    QVariantMap mullvad = Settings::defaults();
    mullvad.remove(QStringLiteral("dohAutomaticMigrationDone"));
    mullvad[QStringLiteral("dohProvider")] = QStringLiteral("mullvad");
    mullvad[QStringLiteral("dohUrl")] = QStringLiteral("https://dns.mullvad.net/dns-query");
    writeRawSettings(mullvad);
    {
        Settings kept;
        CHECK(kept.str(QStringLiteral("dohProvider")) == QStringLiteral("mullvad"));
        CHECK(kept.str(QStringLiteral("dohUrl")) == QStringLiteral("https://dns.mullvad.net/dns-query"));
    }
    QFile::remove(path);
}

static void testChromiumFlags()
{
    const QByteArray oldLock = qgetenv("DEEPTIZ_LOCK_FPS");
    qunsetenv("DEEPTIZ_LOCK_FPS");
    QVariantMap values = Settings::defaults();
    values[QStringLiteral("dohEnabled")] = true;
    values[QStringLiteral("dohProvider")] = QStringLiteral("cloudflare");
    values[QStringLiteral("proxyMode")] = QStringLiteral("none");
    const QStringList flags = Settings::buildChromiumFlags(values);
    CHECK(!flags.contains(QStringLiteral("--disable-frame-rate-limit")));
    CHECK(flags.contains(QStringLiteral("--disable-gpu-vsync")));
    CHECK(flags.contains(QStringLiteral("--dns-over-https-templates=https://1.1.1.1/dns-query")));
    CHECK(flags.contains(QStringLiteral("--no-proxy-server")));
    CHECK(flags.contains(QStringLiteral("--disable-background-networking")));
    CHECK(flags.contains(QStringLiteral("--disable-metrics")));
    CHECK(flags.contains(QStringLiteral("--disable-crash-reporter")));

    // Default automatic DoH: Chromium may use DoH but must not be pinned to a
    // fixed template that breaks resolution on networks where it is blocked.
    QVariantMap autoValues = Settings::defaults();
    CHECK(autoValues.value(QStringLiteral("dohProvider")).toString() == QStringLiteral("automatic"));
    CHECK(autoValues.value(QStringLiteral("setupDone")).toBool() == false);
    for (const char* mode : {"none", "system", "http", "socks5"})
        CHECK(Settings::normalizedProxyMode(QString::fromLatin1(mode)) == QString::fromLatin1(mode));
    CHECK(Settings::normalizedProxyMode(QStringLiteral("bad")) == autoValues.value(QStringLiteral("proxyMode")).toString());
    QVariantMap sys = autoValues;
    sys[QStringLiteral("proxyMode")] = QStringLiteral("system");
    const auto sysFlags = Settings::buildChromiumFlags(sys);
    CHECK(!sysFlags.contains(QStringLiteral("--no-proxy-server")));
    CHECK(!sysFlags.join(' ').contains(QStringLiteral("--proxy-server=")));
    CHECK(sysFlags.contains(QStringLiteral("--disable-background-networking")));
    if (Settings::hasConfiguredSystemProxy()) {
        CHECK(sysFlags.contains(QStringLiteral("--force-webrtc-ip-handling-policy=disable_non_proxied_udp")));
        CHECK(!sysFlags.join(' ').contains(QStringLiteral("--dns-over-https-mode=")));
    }
    autoValues[QStringLiteral("dohEnabled")] = true;
    autoValues[QStringLiteral("dohProvider")] = QStringLiteral("automatic");
    autoValues[QStringLiteral("proxyMode")] = QStringLiteral("none");
    const QStringList autoFlags = Settings::buildChromiumFlags(autoValues);
    CHECK(autoFlags.contains(QStringLiteral("--enable-features=DnsOverHttps,UseDnsHttpsSvcb")));
    CHECK(autoFlags.contains(QStringLiteral("--dns-over-https-mode=automatic")));
    CHECK(!autoFlags.join(QLatin1Char(' ')).contains(QStringLiteral("--dns-over-https-templates=")));
    CHECK(!autoFlags.contains(QStringLiteral("--disable-frame-rate-limit")));
    if (!oldLock.isNull()) qputenv("DEEPTIZ_LOCK_FPS", oldLock);
}

static void testAdBlockerGenerate204()
{
    AdBlocker blocker;
    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    timeout.setInterval(5000);
    QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    QObject::connect(&blocker, &AdBlocker::rulesChanged, &loop, [&loop, &blocker]() {
        if (!blocker.isReloading()) loop.quit();
    });
    blocker.reloadAsync(QStringLiteral("/generate_204?$image\n||tracker.example^"), false);
    timeout.start();
    if (blocker.isReloading()) loop.exec();
    CHECK(!blocker.isReloading());
    CHECK(blocker.hasRules());

    const QUrl yt(QStringLiteral("https://www.youtube.com/generate_204?token=1"));
    const QUrl first(QStringLiteral("https://www.youtube.com/watch?v=x"));
    CHECK(!blocker.shouldBlock(yt, first, QWebEngineUrlRequestInfo::ResourceTypeImage));

    const QUrl tracker(QStringLiteral("https://tracker.example/ad.js"));
    CHECK(blocker.shouldBlock(tracker, first, QWebEngineUrlRequestInfo::ResourceTypeScript));

    const QUrl otherProbe(QStringLiteral("https://example.com/foo/generate_204?x=1"));
    CHECK(blocker.shouldBlock(otherProbe, first, QWebEngineUrlRequestInfo::ResourceTypeImage));
}

static void testSearchHistory()
{
    SearchHistoryStore store;
    store.clear();
    store.addSearch(QStringLiteral("  deep tiz  "), QStringLiteral("google"));
    store.addSearch(QStringLiteral("DEEP TIZ"), QStringLiteral("yandex"));
    store.addSearch(QStringLiteral("qt webengine"), QStringLiteral("google"));
    CHECK(store.count() == 2);
    const QList<SearchEntry> all = store.all();
    CHECK(all.size() == 2);
    if (all.size() == 2) {
        CHECK(all.first().query == QStringLiteral("qt webengine"));
        CHECK(all.at(1).query == QStringLiteral("DEEP TIZ"));
        CHECK(all.at(1).engine == QStringLiteral("yandex"));
        CHECK(all.at(1).count == 2);
    }
    const QList<SearchEntry> found = store.search(QStringLiteral("deep"), 10);
    CHECK(found.size() == 1);
    CHECK(store.search(QStringLiteral("webkit"), 10).isEmpty());
    store.save();
    SearchHistoryStore loaded;
    CHECK(loaded.count() == 2);
    CHECK(loaded.search(QStringLiteral("qt"), 10).size() == 1);
    if (!loaded.all().isEmpty()) loaded.removeById(loaded.all().first().id);
    CHECK(loaded.count() == 1);
    loaded.removeById(loaded.all().first().id);
    CHECK(loaded.count() == 0);
    loaded.clear();
    loaded.addSearch(QStringLiteral("one"), QStringLiteral("google"));
    loaded.clear();
    CHECK(loaded.count() == 0);
}

static void testFontsAndTheme()
{
    Fonts::ensureLoaded();
    CHECK(Fonts::choices().size() == 15);
    CHECK(!Fonts::ids().contains(QStringLiteral("terraria")));
    CHECK(!Fonts::ids().contains(QStringLiteral("minecraft")));
    CHECK(Fonts::ids().contains(QStringLiteral("caveat")));
    CHECK(Fonts::ids().contains(QStringLiteral("pixelify")));
    CHECK(!Fonts::makeFont(QStringLiteral("caveat"), 13).family().isEmpty());
    CHECK(!Fonts::makeFont(QStringLiteral("pixelify"), 13).family().isEmpty());
    CHECK(!QFile::exists(QStringLiteral(":/fonts/terraria.ttf")));
    CHECK(!QFile::exists(QStringLiteral(":/fonts/terraria.woff2")));
    CHECK(!QFile::exists(QStringLiteral(":/fonts/minecraft.ttf")));
    CHECK(!QFile::exists(QStringLiteral(":/fonts/minecraft.woff2")));
    const QStringList walls = { QStringLiteral("aurora"), QStringLiteral("mountains"), QStringLiteral("forest"),
                                QStringLiteral("ocean"), QStringLiteral("city"), QStringLiteral("sakura"),
                                QStringLiteral("desert"), QStringLiteral("meadow") };
    for (const QString& w : walls) CHECK(Theme::wallpaperFor(QStringLiteral("slate")).size() > 0);
    CHECK(Theme::presetIds().size() >= 5);
    CHECK(!Theme::presetTitle(QStringLiteral("slate")).isEmpty());
}

int main(int argc, char** argv)
{
    QTemporaryDir home;
    if (!home.isValid()) return 2;
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QStringLiteral("/.config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QStringLiteral("/.local/share")).toUtf8());
    QByteArray platform = qgetenv("QT_QPA_PLATFORM");
    if (platform.isEmpty()) platform = QByteArrayLiteral("offscreen");
    qputenv("QT_QPA_PLATFORM", platform);
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("DeepTizTests"));
    QCoreApplication::setApplicationName(QStringLiteral("DeepTizTests"));
    I18n::setLanguage(QStringLiteral("en"));
    testPermissionsAndUpdatePolicy();
    testAuditPolicies();
    testFilterUpdateStream();
    testAiBoundedTextPreview();
    testAttachmentChunking();
    testAttachmentTransfer();
    testGenericRuleIndex();
    testAiWebContextLifetime();
    testAiMemoryMerge();
    testCompactDomains();
    testPasswordVault();
    testStreamingFilters();
    testAiAttachmentPayload();
    testUtil();
    testI18n();
    testBookmarks();
    testBookmarkPortability();
    testSearchHistory();
    testSettings();
    testRetiredFontMigration();
    testPrivacyPresets();
    testOnboardingAndDohMigration();
    testChromiumFlags();
    testAdBlockerGenerate204();
    testFontsAndTheme();
    if (failures == 0) std::printf("All DeepTiz core tests passed.\n");
    else std::fprintf(stderr, "%d test(s) failed.\n", failures);
    return failures == 0 ? 0 : 1;
}
