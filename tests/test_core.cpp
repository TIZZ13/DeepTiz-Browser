#include "adblocker.h"
#include "fonts.h"
#include "i18n.h"
#include "settings.h"
#include "stores.h"
#include "theme.h"
#include "util.h"

#include <QApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>
#include <QDebug>

#include <cstdio>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { ++failures; std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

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
    CHECK(disk.value(QStringLiteral("uiFont")).toString() == QStringLiteral("terraria"));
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
    CHECK(Fonts::choices().size() >= 17);
    CHECK(Fonts::ids().contains(QStringLiteral("terraria")));
    CHECK(Fonts::ids().contains(QStringLiteral("minecraft")));
    CHECK(!Fonts::makeFont(QStringLiteral("terraria"), 13).family().isEmpty());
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
    testUtil();
    testI18n();
    testBookmarks();
    testBookmarkPortability();
    testSearchHistory();
    testSettings();
    testPrivacyPresets();
    testOnboardingAndDohMigration();
    testChromiumFlags();
    testAdBlockerGenerate204();
    testFontsAndTheme();
    if (failures == 0) std::printf("All DeepTiz core tests passed.\n");
    else std::fprintf(stderr, "%d test(s) failed.\n", failures);
    return failures == 0 ? 0 : 1;
}
