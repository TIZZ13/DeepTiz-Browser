#include "bridge.h"
#include "extensionmanager.h"
#include "updatemanager.h"
#include "adblocker.h"
#include "appcore.h"
#include "browsertab.h"
#include "browserwindow.h"
#include "downloadmanager.h"
#include "filescanner.h"
#include "filterupdater.h"
#include "i18n.h"
#include "settings.h"
#include "stores.h"

#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QImageReader>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QPointer>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <QWebEnginePage>

#include <cstdio>
#include "i18n.h"

namespace {

QUrl safePageUrl(AppCore* core, const QString& raw)
{
    if (!core) return {};
    const QString t = raw.trimmed();
    if (t.isEmpty()) return {};
    const QUrl u = core->urlFromInput(t);
    const QString s = u.scheme().toLower();
    if (s == QLatin1String("http") || s == QLatin1String("https") || s == QLatin1String("deeptiz")) {
        return u;
    }
    return {};
}

bool isWebUrl(const QString& raw)
{
    const QUrl u(raw);
    const QString s = u.scheme().toLower();
    return u.isValid() && !u.host().isEmpty() && (s == QLatin1String("http") || s == QLatin1String("https"));
}

bool rasterWallpaperOk(const QString& path)
{
    QImageReader reader(path);
    reader.setDecideFormatFromContent(true);
    if (!reader.canRead()) return false;
    const QByteArray fmt = reader.format().toLower();
    if (fmt != "png" && fmt != "jpeg" && fmt != "jpg" && fmt != "webp" && fmt != "bmp") return false;
    const QSize sz = reader.size();
    if (!sz.isValid() || sz.width() <= 0 || sz.height() <= 0 || sz.width() > 16384 || sz.height() > 16384)
        return false;
    return true;
}

QString runTool(const QString& program, const QStringList& args, int timeoutMs, int* exitCode = nullptr)
{
    const QString exe = QStandardPaths::findExecutable(program);
    if (exe.isEmpty()) {
        if (exitCode) *exitCode = -1;
        return {};
    }
    QProcess proc;
    proc.start(exe, args);
    if (!proc.waitForStarted(1000)) {
        if (exitCode) *exitCode = -1;
        return {};
    }
    if (!proc.waitForFinished(timeoutMs)) {
        proc.kill();
        proc.waitForFinished(400);
        if (exitCode) *exitCode = -1;
        return {};
    }
    if (exitCode) *exitCode = proc.exitStatus() == QProcess::NormalExit ? proc.exitCode() : -1;
    return QString::fromLocal8Bit(proc.readAllStandardOutput()).trimmed();
}

bool defaultBrowserIsUs()
{
#ifdef Q_OS_WIN
    return false;
#else
    const QString desktop = QStringLiteral("deeptiz-browser.desktop");
    const QString settings = runTool(QStringLiteral("xdg-settings"),
                                     { QStringLiteral("get"), QStringLiteral("default-web-browser") }, 1800);
    if (settings.endsWith(desktop, Qt::CaseInsensitive) || settings.compare(QStringLiteral("deeptiz-browser"), Qt::CaseInsensitive) == 0)
        return true;
    for (const QString& mime : { QStringLiteral("x-scheme-handler/https"), QStringLiteral("x-scheme-handler/http") }) {
        const QString out = runTool(QStringLiteral("xdg-mime"),
                                    { QStringLiteral("query"), QStringLiteral("default"), mime }, 1800);
        if (out.endsWith(desktop, Qt::CaseInsensitive) || out.compare(QStringLiteral("deeptiz-browser"), Qt::CaseInsensitive) == 0)
            return true;
    }
    return false;
#endif
}

QVariantMap configureDefaultBrowser()
{
    QVariantMap out;
#ifdef Q_OS_WIN
    QDesktopServices::openUrl(QUrl(QStringLiteral("ms-settings:defaultapps")));
    out[QStringLiteral("ok")] = false;
    out[QStringLiteral("isDefault")] = false;
    out[QStringLiteral("manual")] = true;
    out[QStringLiteral("message")] = QStringLiteral("Открылись настройки Windows. Выбери DeepTiz в разделе «Приложения по умолчанию».");
    return out;
#else
    bool attempted = false;
    const QString desktop = QStringLiteral("deeptiz-browser.desktop");
    int rc = -1;
    if (!QStandardPaths::findExecutable(QStringLiteral("xdg-settings")).isEmpty()) {
        runTool(QStringLiteral("xdg-settings"),
                { QStringLiteral("set"), QStringLiteral("default-web-browser"), desktop }, 3500, &rc);
        attempted = true;
    }
    if (!QStandardPaths::findExecutable(QStringLiteral("xdg-mime")).isEmpty()) {
        int mimeRc = -1;
        runTool(QStringLiteral("xdg-mime"),
                { QStringLiteral("default"), desktop, QStringLiteral("x-scheme-handler/http"),
                  QStringLiteral("x-scheme-handler/https"), QStringLiteral("text/html"),
                  QStringLiteral("application/xhtml+xml") }, 3500, &mimeRc);
        attempted = true;
        if (mimeRc == 0) rc = 0;
    }
    const bool now = defaultBrowserIsUs();
    out[QStringLiteral("ok")] = now;
    out[QStringLiteral("isDefault")] = now;
    out[QStringLiteral("manual")] = !now;
    if (now) {
        out[QStringLiteral("message")] = QStringLiteral("Готово: DeepTiz Browser выбран браузером по умолчанию.");
    } else if (attempted) {
        out[QStringLiteral("message")] = QStringLiteral("Система не подтвердила выбор автоматически. Открой настройки системы → «Приложения по умолчанию» и выбери DeepTiz Browser.");
    } else {
        out[QStringLiteral("message")] = QStringLiteral("Не удалось найти системные настройки по умолчанию. Выбери DeepTiz Browser в параметрах системы вручную.");
    }
    return out;
#endif
}

} // namespace

PageBridge::PageBridge(AppCore* core, BrowserTab* tab, QWebEnginePage* page, QObject* parent, BrowserWindow* window)
    : QObject(parent), m_core(core), m_tab(tab), m_page(page), m_window(window)
{
    if (m_core) {
        connect(m_core->settings(), &Settings::changed, this, [this](const QString&, const QVariant&) {
            if (allowed()) emit settingsChanged(state());
        });
        connect(m_core->extensions(), &ExtensionManager::changed, this, &PageBridge::extensionsChanged);
        connect(m_core->extensions(), &ExtensionManager::installed, this, &PageBridge::extensionInstalled);
        connect(m_core->extensions(), &ExtensionManager::errorOccurred, this, &PageBridge::extensionError);
        connect(m_core->updateManager(), &UpdateManager::statusChanged, this, &PageBridge::updateStatusChanged);
    }
}

BrowserWindow* PageBridge::ownerWindow() const
{
    if (m_window) return m_window;
    return m_tab ? m_tab->browserWindow() : nullptr;
}

bool PageBridge::allowed() const
{
    if (!m_core || !m_page) return false;
    const QUrl u = m_page->url();
    if (u.scheme() != QLatin1String("deeptiz")) return false;
    if (m_tab) {
        const QUrl tabUrl = m_tab->url();
        return tabUrl.scheme() == QLatin1String("deeptiz")
               && m_tab->browserWindow() != nullptr;
    }
    // Отдельное представление внутренних страниц (боковая панель настроек).
    return m_window != nullptr;
}

QVariantMap PageBridge::state() const
{
    QVariantMap s;
    s[QStringLiteral("settings")] = m_core->settings()->all();
    QVariantMap ui = m_core->buildUiState();
    ui[QStringLiteral("private")] = m_tab ? m_tab->isPrivate() : (m_window && m_window->isPrivate());
    s[QStringLiteral("ui")] = ui;
    return s;
}

QVariantMap PageBridge::getState()
{
    if (!allowed()) return {};
    return state();
}

QVariantMap PageBridge::setSetting(const QString& key, const QVariant& value)
{
    if (!allowed()) return {};
    QVariantMap out;
    const QVariantMap defs = Settings::defaults();
    if (!defs.contains(key)) {
        out[QStringLiteral("ok")] = false;
        return out;
    }
    static const QSet<QString> internalOnly = {
        QStringLiteral("sessionUrls"), QStringLiteral("pinnedUrls"), QStringLiteral("blockedTotal"),
        QStringLiteral("firefoxCookieImportDone"), QStringLiteral("customWallpaperPath"),
        QStringLiteral("googleCaptchaCookiesRestored"), QStringLiteral("googleEnidCleanupDone"),
        QStringLiteral("privacyPreset"), QStringLiteral("onboardingDone"),
        QStringLiteral("setupDone"), QStringLiteral("dohCloudflareMigrationDone"),
        QStringLiteral("dohAutomaticMigrationDone")
    };
    if (internalOnly.contains(key)) {
        out[QStringLiteral("ok")] = false;
        return out;
    }
    m_core->settings()->setValue(key, value);
    out = state();
    out[QStringLiteral("ok")] = true;
    out[QStringLiteral("restartRequired")] = Settings::requiresRestart(key);
    return out;
}

QVariantMap PageBridge::applyPrivacyPreset(const QString& name)
{
    if (!allowed()) return {};
    m_core->settings()->applyPrivacyPreset(name);
    return state();
}

QVariantMap PageBridge::resetSettings()
{
    if (!allowed()) return {};
    m_core->settings()->resetAll();
    return state();
}

QVariantMap PageBridge::finishOnboarding()
{
    if (!allowed()) return {};
    m_core->settings()->setValue(QStringLiteral("onboardingDone"), true);
    QVariantMap out = state();
    out[QStringLiteral("ok")] = true;
    if (m_tab) {
        const QUrl u = m_page ? m_page->url() : QUrl();
        if (u.scheme() == QLatin1String("deeptiz") && u.host() == QLatin1String("welcome")) {
            const QString next = m_core->settings()->flag(QStringLiteral("setupDone"))
                                     ? QStringLiteral("deeptiz://newtab")
                                     : QStringLiteral("deeptiz://setup");
            QTimer::singleShot(0, m_tab, [tab = QPointer<BrowserTab>(m_tab), next]() {
                if (tab) tab->loadUrl(QUrl(next));
            });
        }
    }
    return out;
}

QVariantMap PageBridge::finishFirstRunSetup()
{
    if (!allowed()) return {};
    m_core->settings()->setValue(QStringLiteral("setupDone"), true);
    QVariantMap out = state();
    out[QStringLiteral("ok")] = true;
    if (m_tab) {
        const QUrl u = m_page ? m_page->url() : QUrl();
        if (u.scheme() == QLatin1String("deeptiz") && u.host() == QLatin1String("setup")) {
            QTimer::singleShot(0, m_tab, [tab = QPointer<BrowserTab>(m_tab)]() {
                if (tab) tab->loadUrl(QUrl(QStringLiteral("deeptiz://newtab")));
            });
        }
    }
    return out;
}

bool PageBridge::isDefaultBrowser()
{
    if (!allowed()) return false;
    return defaultBrowserIsUs();
}

QVariantMap PageBridge::makeDefaultBrowser()
{
    QVariantMap out;
    if (!allowed()) {
        out[QStringLiteral("ok")] = false;
        out[QStringLiteral("isDefault")] = false;
        out[QStringLiteral("manual")] = false;
        out[QStringLiteral("message")] = QStringLiteral("Действие доступно только на внутренних страницах DeepTiz.");
        return out;
    }
    return configureDefaultBrowser();
}

QVariantMap PageBridge::exportBookmarksFile()
{
    QVariantMap out;
    if (!allowed()) return out;
    const QString path = QFileDialog::getSaveFileName(
        ownerWindow(), I18n::t(QStringLiteral("Экспорт закладок")),
        QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)).filePath(QStringLiteral("deeptiz-bookmarks.html")),
        QStringLiteral("HTML (*.html);;JSON (*.json)"), nullptr, QFileDialog::DontUseNativeDialog);
    if (path.isEmpty()) { out[QStringLiteral("ok")] = false; return out; }
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) { out[QStringLiteral("ok")] = false; return out; }
    const QByteArray data = path.endsWith(QLatin1String(".json"), Qt::CaseInsensitive)
                            ? m_core->bookmarks()->exportJson()
                            : m_core->bookmarks()->exportNetscapeHtml().toUtf8();
    f.write(data);
    const bool ok = f.commit();
    out[QStringLiteral("ok")] = ok;
    out[QStringLiteral("path")] = path;
    return out;
}

QVariantMap PageBridge::importBookmarksFile()
{
    QVariantMap out;
    if (!allowed()) return out;
    const QString path = QFileDialog::getOpenFileName(
        ownerWindow(), I18n::t(QStringLiteral("Импорт закладок")),
        QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation),
        QStringLiteral("Bookmarks (*.html *.htm *.json);;All files (*)"), nullptr,
        QFileDialog::DontUseNativeDialog);
    if (path.isEmpty()) { out[QStringLiteral("ok")] = false; return out; }
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly) || f.size() > 30 * 1024 * 1024) {
        out[QStringLiteral("ok")] = false;
        return out;
    }
    const QByteArray data = f.readAll();
    int n = 0;
    if (path.endsWith(QLatin1String(".json"), Qt::CaseInsensitive)) n = m_core->bookmarks()->importJson(data);
    else n = m_core->bookmarks()->importNetscapeHtml(QString::fromUtf8(data));
    out = state();
    out[QStringLiteral("ok")] = true;
    out[QStringLiteral("imported")] = n;
    return out;
}

QVariantMap PageBridge::exportSettingsFile()
{
    QVariantMap out;
    if (!allowed()) return out;
    const QString path = QFileDialog::getSaveFileName(
        ownerWindow(), I18n::t(QStringLiteral("Экспорт настроек")),
        QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)).filePath(QStringLiteral("deeptiz-settings.json")),
        QStringLiteral("JSON (*.json)"), nullptr, QFileDialog::DontUseNativeDialog);
    if (path.isEmpty()) { out[QStringLiteral("ok")] = false; return out; }
    QVariantMap data = m_core->settings()->all();
    for (const QString& k : { QStringLiteral("sessionUrls"), QStringLiteral("pinnedUrls"), QStringLiteral("onboardingDone"),
                              QStringLiteral("setupDone"), QStringLiteral("dohCloudflareMigrationDone"),
                              QStringLiteral("dohAutomaticMigrationDone"),
                              QStringLiteral("firefoxCookieImportDone"), QStringLiteral("googleCaptchaCookiesRestored"),
                              QStringLiteral("googleEnidCleanupDone"), QStringLiteral("blockedTotal"), QStringLiteral("customWallpaperPath"), QStringLiteral("downloadDir") }) {
        data.remove(k);
    }
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) { out[QStringLiteral("ok")] = false; return out; }
    f.write(QJsonDocument(QJsonObject::fromVariantMap(data)).toJson(QJsonDocument::Indented));
    const bool ok = f.commit();
    out[QStringLiteral("ok")] = ok;
    out[QStringLiteral("path")] = path;
    return out;
}

QVariantMap PageBridge::importSettingsFile()
{
    QVariantMap out;
    if (!allowed()) return out;
    const QString path = QFileDialog::getOpenFileName(
        ownerWindow(), I18n::t(QStringLiteral("Импорт настроек")),
        QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation),
        QStringLiteral("JSON (*.json);;All files (*)"), nullptr, QFileDialog::DontUseNativeDialog);
    if (path.isEmpty()) { out[QStringLiteral("ok")] = false; return out; }
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly) || f.size() > 2 * 1024 * 1024) {
        out[QStringLiteral("ok")] = false;
        return out;
    }
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        out[QStringLiteral("ok")] = false;
        return out;
    }
    const QJsonObject obj = doc.object();
    const QVariantMap defs = Settings::defaults();
    static const QSet<QString> blocked = {
        QStringLiteral("sessionUrls"), QStringLiteral("pinnedUrls"), QStringLiteral("customWallpaperPath"), QStringLiteral("downloadDir"),
        QStringLiteral("onboardingDone"), QStringLiteral("setupDone"),
        QStringLiteral("dohCloudflareMigrationDone"), QStringLiteral("dohAutomaticMigrationDone"),
        QStringLiteral("firefoxCookieImportDone"),
        QStringLiteral("googleCaptchaCookiesRestored"), QStringLiteral("googleEnidCleanupDone"),
        QStringLiteral("blockedTotal")
    };
    int imported = 0;
    for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
        if (!defs.contains(it.key()) || blocked.contains(it.key())) continue;
        m_core->settings()->setValue(it.key(), it.value().toVariant());
        ++imported;
    }
    m_core->settings()->saveNow();
    out = state();
    out[QStringLiteral("ok")] = true;
    out[QStringLiteral("imported")] = imported;
    return out;
}

QVariantMap PageBridge::importFirefoxCookies()
{
    if (!allowed()) return {};
    const int n = m_core->importFirefoxSearchCookies();
    QVariantMap out = state();
    out[QStringLiteral("imported")] = n;
    return out;
}

QVariantMap PageBridge::chooseWallpaper()
{
    if (!allowed()) return {};
    QString start = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    if (start.isEmpty() || !QDir(start).exists()) start = QDir::homePath();
    const QString path = QFileDialog::getOpenFileName(
        ownerWindow(), I18n::t(QStringLiteral("Выберите обои для новой вкладки")), start,
        I18n::t(QStringLiteral("Изображения (*.png *.jpg *.jpeg *.webp *.bmp)")), nullptr,
        QFileDialog::DontUseNativeDialog);
    if (path.isEmpty()) return {};
    const QFileInfo fi(path);
    if (!fi.exists() || fi.isSymLink() || !fi.isFile() || fi.size() > 30 * 1024 * 1024
        || !rasterWallpaperOk(fi.absoluteFilePath())) {
        return {};
    }
    m_core->settings()->setValue(QStringLiteral("customWallpaperPath"), fi.absoluteFilePath());
    m_core->settings()->setValue(QStringLiteral("newTabWallpaper"), QStringLiteral("custom"));
    return state();
}

QString PageBridge::getWallpaperDataUrl()
{
    if (!allowed()) return {};
    const QString path = m_core->settings()->str(QStringLiteral("customWallpaperPath")).trimmed();
    if (path.isEmpty()) return {};
    const QFileInfo fi(path);
    if (fi.isSymLink() || !fi.exists() || !fi.isFile() || fi.size() > 30 * 1024 * 1024) return {};
    if (!rasterWallpaperOk(fi.absoluteFilePath())) return {};
    QFile f(fi.absoluteFilePath());
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QByteArray data = f.readAll();
    QImageReader reader(fi.absoluteFilePath());
    reader.setDecideFormatFromContent(true);
    QString mime;
    const QByteArray fmt = reader.format().toLower();
    if (fmt == "png") mime = QStringLiteral("image/png");
    else if (fmt == "jpeg" || fmt == "jpg") mime = QStringLiteral("image/jpeg");
    else if (fmt == "webp") mime = QStringLiteral("image/webp");
    else if (fmt == "bmp") mime = QStringLiteral("image/bmp");
    else return {};
    return QStringLiteral("data:%1;base64,%2").arg(mime, QString::fromLatin1(data.toBase64()));
}

void PageBridge::submitInput(const QString& text)
{
    if (qEnvironmentVariableIsSet("DEEPTIZ_DEBUG")) {
        std::fprintf(stderr, "[DeepTiz] submitInput: %s\n", qPrintable(text));
    }
    if (!allowed()) return;
    if (text.trimmed().isEmpty()) return;
    const QUrl u = safePageUrl(m_core, text);
    if (!u.isValid() || u.isEmpty()) return;
    const bool priv = m_tab ? m_tab->isPrivate() : (m_window && m_window->isPrivate());
    if (!priv && m_core->isSearchInput(text)) m_core->recordSearch(text);
    if (m_tab) m_tab->loadUrl(u);
    else if (BrowserWindow* w = ownerWindow()) w->addTab(u, true, false);
}

void PageBridge::search(const QString& query)
{
    if (!allowed()) return;
    const QString q = query.trimmed();
    if (q.isEmpty()) return;
    const bool priv = m_tab ? m_tab->isPrivate() : (m_window && m_window->isPrivate());
    if (!priv) m_core->recordSearch(q);
    const QUrl u(m_core->searchUrl(q));
    if (m_tab) m_tab->loadUrl(u);
    else if (BrowserWindow* w = ownerWindow()) w->addTab(u, true, false);
}

void PageBridge::openUrl(const QString& url)
{
    if (!allowed()) return;
    const QUrl u = safePageUrl(m_core, url);
    if (!u.isValid() || u.isEmpty()) return;
    if (m_tab) m_tab->loadUrl(u);
    else if (BrowserWindow* w = ownerWindow()) w->addTab(u, true, false);
}

void PageBridge::openUrlInNewTab(const QString& url, bool background)
{
    if (!allowed()) return;
    BrowserWindow* w = ownerWindow();
    if (!w) return;
    const QUrl u = safePageUrl(m_core, url);
    if (!u.isValid() || u.isEmpty()) return;
    w->addTab(u, !background, background);
}

void PageBridge::retry()
{
    if (!allowed() || !m_tab) return;
    m_tab->retry();
}

void PageBridge::goBack()
{
    if (!allowed() || !m_tab) return;
    m_tab->goBack();
}

bool PageBridge::isBookmarked(const QString& url)
{
    if (!allowed() || !isWebUrl(url)) return false;
    return m_core->bookmarks()->contains(url);
}

bool PageBridge::toggleBookmark(const QString& url, const QString& title)
{
    if (!allowed() || !isWebUrl(url)) return false;
    return m_core->bookmarks()->toggle(url, title);
}

QVariantList PageBridge::getBookmarks()
{
    QVariantList out;
    if (!allowed()) return out;
    const QList<Bookmark> items = m_core->bookmarks()->all();
    for (const Bookmark& b : items) {
        QVariantMap m;
        m[QStringLiteral("id")] = b.id;
        m[QStringLiteral("type")] = b.type;
        m[QStringLiteral("parentId")] = b.parentId;
        m[QStringLiteral("url")] = b.url;
        m[QStringLiteral("title")] = b.title;
        m[QStringLiteral("addedAt")] = static_cast<double>(b.addedAt);
        m[QStringLiteral("favicon")] = b.url.isEmpty() ? QString() : m_core->faviconDataUrl(b.url);
        out.append(m);
    }
    return out;
}

QVariantList PageBridge::getHistory(const QString& query, int limit)
{
    QVariantList out;
    if (!allowed()) return out;
    if (limit <= 0) limit = 300;
    limit = qMin(limit, 2000);
    const QList<HistoryEntry> items = m_core->history()->search(query, limit);
    for (const HistoryEntry& e : items) {
        QVariantMap m;
        m[QStringLiteral("id")] = static_cast<double>(e.id);
        m[QStringLiteral("url")] = e.url;
        m[QStringLiteral("title")] = e.title;
        m[QStringLiteral("visitedAt")] = static_cast<double>(e.visitedAt);
        m[QStringLiteral("time")] = QDateTime::fromMSecsSinceEpoch(e.visitedAt).toString(Qt::ISODate);
        m[QStringLiteral("visitCount")] = e.visitCount;
        m[QStringLiteral("favicon")] = m_core->faviconDataUrl(e.url);
        out.append(m);
    }
    return out;
}

void PageBridge::removeHistory(double id)
{
    if (!allowed()) return;
    m_core->history()->removeById(static_cast<qint64>(id));
}

void PageBridge::clearHistory()
{
    if (!allowed()) return;
    m_core->history()->clear();
}

QVariantList PageBridge::getSearchHistory(const QString& query, int limit)
{
    QVariantList out;
    if (!allowed()) return out;
    const bool priv = m_tab ? m_tab->isPrivate() : (m_window && m_window->isPrivate());
    if (priv) return out;
    if (!m_core->searchHistory()) return out;
    const QList<SearchEntry> items = m_core->searchHistory()->search(query, limit);
    for (const SearchEntry& e : items) {
        QVariantMap m;
        m[QStringLiteral("id")] = static_cast<double>(e.id);
        m[QStringLiteral("query")] = e.query;
        m[QStringLiteral("engine")] = e.engine;
        m[QStringLiteral("searchedAt")] = static_cast<double>(e.searchedAt);
        m[QStringLiteral("time")] = QDateTime::fromMSecsSinceEpoch(e.searchedAt).toString(Qt::ISODate);
        m[QStringLiteral("count")] = e.count;
        out.append(m);
    }
    return out;
}

void PageBridge::removeSearchHistory(double id)
{
    if (!allowed() || !m_core->searchHistory()) return;
    m_core->searchHistory()->removeById(static_cast<qint64>(id));
}

void PageBridge::clearSearchHistory()
{
    if (!allowed() || !m_core->searchHistory()) return;
    m_core->searchHistory()->clear();
}

QVariantList PageBridge::getDownloads()
{
    QVariantList out;
    if (!allowed()) return out;
    DownloadManager* dm = m_core->downloads();
    const QList<DownloadItem> items = dm->items();
    for (const DownloadItem& d : items) {
        QVariantMap m;
        m[QStringLiteral("id")] = static_cast<double>(d.id);
        m[QStringLiteral("url")] = d.url;
        m[QStringLiteral("fileName")] = d.fileName;
        m[QStringLiteral("path")] = d.path;
        m[QStringLiteral("mime")] = d.mime;
        m[QStringLiteral("received")] = static_cast<double>(d.received);
        m[QStringLiteral("total")] = static_cast<double>(d.total);
        int pct = 0;
        if (d.total > 0) pct = static_cast<int>((d.received * 100) / d.total);
        else if (d.state == QWebEngineDownloadRequest::DownloadCompleted) pct = 100;
        pct = qBound(0, pct, 100);
        m[QStringLiteral("percent")] = pct;

        QString stateText;
        switch (d.state) {
        case QWebEngineDownloadRequest::DownloadRequested: stateText = I18n::t(QStringLiteral("Запрошено")); break;
        case QWebEngineDownloadRequest::DownloadInProgress:
            stateText = d.paused ? I18n::t(QStringLiteral("На паузе")) : I18n::t(QStringLiteral("Загружается"));
            break;
        case QWebEngineDownloadRequest::DownloadCompleted: stateText = I18n::t(QStringLiteral("Завершено")); break;
        case QWebEngineDownloadRequest::DownloadCancelled: stateText = I18n::t(QStringLiteral("Отменено")); break;
        case QWebEngineDownloadRequest::DownloadInterrupted:
            stateText = I18n::t(QStringLiteral("Прервано"));
            break;
        default: stateText = I18n::t(QStringLiteral("Неизвестно")); break;
        }
        const bool active = d.state == QWebEngineDownloadRequest::DownloadRequested
                            || d.state == QWebEngineDownloadRequest::DownloadInProgress;
        m[QStringLiteral("state")] = d.state;
        m[QStringLiteral("stateText")] = stateText;
        m[QStringLiteral("paused")] = d.paused;
        m[QStringLiteral("active")] = active;
        m[QStringLiteral("canPause")] = active && !d.paused && !d.request.isNull();
        m[QStringLiteral("canResume")] = active && d.paused && !d.request.isNull();
        m[QStringLiteral("canCancel")] = active && !d.request.isNull();
        m[QStringLiteral("canOpen")] = d.state == QWebEngineDownloadRequest::DownloadCompleted
                                       && QFileInfo::exists(d.path);
        m[QStringLiteral("reason")] = d.reason;
        m[QStringLiteral("scanLevel")] = FileScan::levelFromState(d.scanState);
        m[QStringLiteral("scanState")] = FileScan::statusKey(d.scanState);
        m[QStringLiteral("scanLabel")] = FileScan::statusLabel(d.scanState);
        m[QStringLiteral("scanSummary")] = d.scanSummary;
        m[QStringLiteral("scanDetails")] = d.scanDetails;
        out.append(m);
    }
    return out;
}

void PageBridge::pauseDownload(double id)
{
    if (!allowed()) return;
    m_core->downloads()->pauseDownload(static_cast<quint32>(id));
}

void PageBridge::resumeDownload(double id)
{
    if (!allowed()) return;
    m_core->downloads()->resumeDownload(static_cast<quint32>(id));
}

void PageBridge::cancelDownload(double id)
{
    if (!allowed()) return;
    m_core->downloads()->cancelDownload(static_cast<quint32>(id));
}

void PageBridge::openDownload(double id)
{
    if (!allowed()) return;
    m_core->downloads()->openDownload(static_cast<quint32>(id));
}

void PageBridge::openDownloadsFolder()
{
    if (!allowed()) return;
    m_core->downloads()->openDownloadsFolder();
}

void PageBridge::removeDownload(double id)
{
    if (!allowed()) return;
    m_core->downloads()->removeItem(static_cast<quint32>(id));
}

void PageBridge::clearFinishedDownloads()
{
    if (!allowed()) return;
    m_core->downloads()->clearFinished();
}

void PageBridge::clearBrowsingData(const QString& scope)
{
    if (!allowed()) return;
    static const QStringList scopes = {
        QStringLiteral("cache"), QStringLiteral("cookies"), QStringLiteral("history"),
        QStringLiteral("storage"), QStringLiteral("all")
    };
    if (!scopes.contains(scope)) return;
    m_core->clearBrowsingData(scope);
}

void PageBridge::updateFilterLists()
{
    if (!allowed()) return;
    m_core->filterUpdater()->updateNow();
}

void PageBridge::applyCustomFilters(const QString& text)
{
    if (!allowed()) return;
    m_core->settings()->setValue(QStringLiteral("customFilters"), text);
}

void PageBridge::restartBrowser()
{
    if (!allowed()) return;
    m_core->restartBrowser();
}

QVariantList PageBridge::getExtensions()
{
    if (!allowed() || !m_core || !m_core->extensions()) return {};
    return m_core->extensions()->list();
}

QVariantMap PageBridge::installExtensionFromFile()
{
    if (!allowed() || !m_core || !m_core->extensions()) return { { QStringLiteral("ok"), false } };
    const QString path = QFileDialog::getOpenFileName(ownerWindow(), I18n::t(QStringLiteral("Установить расширение")),
                                                      QDir::homePath(),
                                                      QStringLiteral("Extensions (*.crx *.zip);;All files (*)"));
    if (path.isEmpty()) return { { QStringLiteral("ok"), false }, { QStringLiteral("cancelled"), true } };
    return m_core->extensions()->installFromFile(path);
}

QVariantMap PageBridge::installExtensionFromStore(const QString& input)
{
    if (!allowed() || !m_core || !m_core->extensions()) return { { QStringLiteral("ok"), false } };
    return m_core->extensions()->installFromStore(input);
}

QVariantMap PageBridge::setExtensionEnabled(const QString& id, bool enabled)
{
    if (!allowed() || !m_core || !m_core->extensions()) return { { QStringLiteral("ok"), false } };
    return m_core->extensions()->setEnabled(id, enabled);
}

QVariantMap PageBridge::removeExtension(const QString& id)
{
    if (!allowed() || !m_core || !m_core->extensions()) return { { QStringLiteral("ok"), false } };
    return m_core->extensions()->removeExtension(id);
}

QVariantMap PageBridge::getUpdateState()
{
    if (!allowed() || !m_core || !m_core->updateManager()) return {};
    return m_core->updateManager()->state();
}

void PageBridge::checkForUpdates()
{
    if (!allowed() || !m_core || !m_core->updateManager()) return;
    m_core->updateManager()->checkForUpdates(true);
}

QVariantMap PageBridge::installUpdate()
{
    if (!allowed() || !m_core || !m_core->updateManager()) return { { QStringLiteral("ok"), false } };
    return m_core->updateManager()->installUpdate();
}
