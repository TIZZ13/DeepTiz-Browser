#include "appcore.h"
#include "settings.h"
#include "fonts.h"
#include "localproxy.h"
#include "util.h"

#include <QApplication>
#include <QFont>
#include <QFontDatabase>
#include <QIcon>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLockFile>
#include <QLocalServer>
#include <QLocalSocket>
#include <QMessageBox>
#include <QStandardPaths>
#include <QSaveFile>
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QWebEngineUrlScheme>
#include <cstdio>
#if !defined(Q_OS_WIN)
#  include <sys/stat.h>
#else
#  include <qt_windows.h>
#  include <shobjidl.h>
#endif

static bool hasInstalledProxyExtension()
{
    const QString root = dt::dataDir() + QStringLiteral("/extensions");
    const QString statePath = root + QStringLiteral("/state.json");
    if (!QFileInfo::exists(statePath)) return false;
    // The boolean only depends on installed extension manifests (permissions in
    // manifest files), not on storage updates written into state.json every
    // session. Build a cheap key from extension directories + manifest stats
    // so frequent storage saves do not invalidate the cache.
    QStringList manifestKeys;
    const QDir extDir(root);
    const QFileInfoList entries = extDir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QFileInfo& entry : entries) {
        const QFileInfo manifest(entry.absoluteFilePath() + QStringLiteral("/manifest.json"));
        if (!manifest.exists()) continue;
        manifestKeys << QStringLiteral("%1:%2:%3").arg(entry.fileName())
                            .arg(manifest.size()).arg(manifest.lastModified().toMSecsSinceEpoch());
    }
    const QString cacheKey = QString::fromLatin1(
        QCryptographicHash::hash(manifestKeys.join(QLatin1Char('\n')).toUtf8(), QCryptographicHash::Sha1).toHex());
    QFile cacheFile(root + QStringLiteral("/.proxy-permission"));
    if (cacheFile.open(QIODevice::ReadOnly)) {
        const QList<QByteArray> parts = cacheFile.readAll().trimmed().split(' ');
        if (parts.size() == 2 && parts[0] == cacheKey.toLatin1()) {
            return parts[1] == "1";
        }
    }
    bool found = false;
    QFile stateFile(statePath);
    if (stateFile.open(QIODevice::ReadOnly)) {
        QJsonParseError err{};
        const QJsonDocument stateDoc = QJsonDocument::fromJson(stateFile.readAll(), &err);
        if (err.error == QJsonParseError::NoError && stateDoc.isObject()) {
            const QJsonObject exts = stateDoc.object().value(QStringLiteral("extensions")).toObject();
            for (auto it = exts.constBegin(); it != exts.constEnd() && !found; ++it) {
                const QString id = it.key();
                if (id.isEmpty() || id.contains(QLatin1Char('/')) || id.contains(QLatin1String(".."))) continue;
                QFile manifestFile(root + QLatin1Char('/') + id + QStringLiteral("/manifest.json"));
                if (!manifestFile.open(QIODevice::ReadOnly)) continue;
                QJsonParseError merr{};
                const QJsonDocument mdoc = QJsonDocument::fromJson(manifestFile.readAll(), &merr);
                if (merr.error != QJsonParseError::NoError || !mdoc.isObject()) continue;
                const QJsonObject mobj = mdoc.object();
                for (const QString& key : { QStringLiteral("permissions"), QStringLiteral("optional_permissions") }) {
                    const QJsonArray arr = mobj.value(key).toArray();
                    for (const QJsonValue& v : arr) {
                        if (v.toString() == QLatin1String("proxy")) { found = true; break; }
                    }
                    if (found) break;
                }
            }
        }
    }
    QSaveFile cacheWrite(root + QStringLiteral("/.proxy-permission"));
    if (cacheWrite.open(QIODevice::WriteOnly)) {
        cacheWrite.write(cacheKey.toLatin1() + (found ? " 1" : " 0"));
        cacheWrite.commit();
    }
    return found;
}

static void prepareBootFlags()
{
    QVariantMap boot = Settings::defaults();
    const QVariantMap stored = Settings::peek();
    for (auto it = stored.constBegin(); it != stored.constEnd(); ++it) {
        if (boot.contains(it.key())) boot.insert(it.key(), it.value());
    }
    // Keep the very first updated launch consistent with Settings migration:
    // old fixed DoH endpoints must not be pinned before AppCore loads settings.
    static const QStringList validProviders = { QStringLiteral("automatic"), QStringLiteral("cloudflare"),
        QStringLiteral("quad9"), QStringLiteral("mullvad"), QStringLiteral("custom") };
    QString provider = boot.value(QStringLiteral("dohProvider")).toString();
    if (!validProviders.contains(provider)) provider = QStringLiteral("automatic");
    if (!stored.contains(QStringLiteral("dohAutomaticMigrationDone"))
        && (stored.isEmpty() || provider.isEmpty()
            || provider == QLatin1String("cloudflare") || provider == QLatin1String("quad9"))) {
        provider = QStringLiteral("automatic");
        boot[QStringLiteral("dohUrl")] = QString();
    }
    boot[QStringLiteral("dohProvider")] = provider;
    Settings::applyChromiumFlags(boot);
}

#if defined(Q_OS_LINUX)
static bool anotherInstanceSameProfile(const QString& dataDirPath)
{
    const QString selfName = QFileInfo(QCoreApplication::applicationFilePath()).fileName();
    const QDir proc(QStringLiteral("/proc"));
    const QStringList entries = proc.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    const QString selfDir = QDir::cleanPath(dataDirPath);
    const QString selfCanonical = QFileInfo(selfDir).canonicalFilePath();
    for (const QString& id : entries) {
        bool ok = false;
        const qint64 pid = id.toLongLong(&ok);
        if (!ok || pid <= 0 || pid == QCoreApplication::applicationPid())
            continue;
        QFile comm(QStringLiteral("/proc/%1/comm").arg(id));
        if (!comm.open(QIODevice::ReadOnly))
            continue;
        if (QString::fromUtf8(comm.readAll()).trimmed() != selfName)
            continue;
        QFile envFile(QStringLiteral("/proc/%1/environ").arg(id));
        if (!envFile.open(QIODevice::ReadOnly))
            continue;
        QString home;
        QString xdgData;
        const QList<QByteArray> env = envFile.readAll().split('\0');
        for (const QByteArray& entry : env) {
            if (entry.startsWith("HOME="))
                home = QString::fromUtf8(entry.constData() + 5);
            else if (entry.startsWith("XDG_DATA_HOME="))
                xdgData = QString::fromUtf8(entry.constData() + 14);
        }
        if (home.isEmpty())
            continue;
        const QString otherDir = QDir::cleanPath(
            xdgData.isEmpty()
                ? home + QStringLiteral("/.local/share/deeptiz-browser")
                : xdgData + QStringLiteral("/deeptiz-browser"));
        if (selfDir == otherDir)
            return true;
        if (!selfCanonical.isEmpty()) {
            const QString otherCanonical = QFileInfo(otherDir).canonicalFilePath();
            if (!otherCanonical.isEmpty() && selfCanonical == otherCanonical)
                return true;
        }
    }
    return false;
}
#endif

static QString instanceServerName()
{
    const QByteArray hash = QCryptographicHash::hash(dt::dataDir().toUtf8(), QCryptographicHash::Sha1)
                                .toHex()
                                .left(12);
#ifdef Q_OS_WIN
    return QStringLiteral("deeptiz-browser-") + QString::fromLatin1(hash);
#else
    QString base = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (base.isEmpty())
        base = QDir::tempPath();
    return base + QStringLiteral("/deeptiz-browser-") + QString::fromLatin1(hash) + QStringLiteral(".sock");
#endif
}

static bool forwardArgsToRunningInstance(const QStringList& args)
{
    QLocalSocket socket;
    socket.connectToServer(instanceServerName());
    if (!socket.waitForConnected(300))
        return false;
    QJsonArray array;
    for (const QString& arg : args)
        array.append(arg);
    QByteArray payload = QJsonDocument(array).toJson(QJsonDocument::Compact);
    if (payload.size() > 32768)
        return false;
    payload.append('\n');
    socket.write(payload);
    if (!socket.waitForBytesWritten(700))
        return false;
    socket.waitForReadyRead(300);
    socket.disconnectFromServer();
    return true;
}

int main(int argc, char** argv)
{
#if !defined(Q_OS_WIN)
    ::umask(0077);
#endif
    // Only spin up the loopback proxy when an installed extension can actually
    // use chrome.proxy. For normal browsing Chromium talks to the network
    // directly — relaying every connection through a Qt-local proxy made page
    // and tab loads noticeably slower (especially on Windows).
    if (hasInstalledProxyExtension()) {
        LocalProxy::reservePort();
        Settings::setInternalProxyPort(LocalProxy::reservedPort());
    } else {
        Settings::setInternalProxyPort(0);
    }
    prepareBootFlags();

    // Internal pages: deeptiz://newtab, deeptiz://settings, ...
    QWebEngineUrlScheme scheme(QByteArrayLiteral("deeptiz"));
    scheme.setSyntax(QWebEngineUrlScheme::Syntax::HostAndPort);
    scheme.setDefaultPort(443);
    scheme.setFlags(QWebEngineUrlScheme::SecureScheme | QWebEngineUrlScheme::LocalScheme
                    | QWebEngineUrlScheme::LocalAccessAllowed | QWebEngineUrlScheme::CorsEnabled
                    | QWebEngineUrlScheme::FetchApiAllowed);
    QWebEngineUrlScheme::registerScheme(scheme);

    QCoreApplication::setOrganizationName(QStringLiteral("DeepTiz"));
    QCoreApplication::setApplicationName(QStringLiteral("DeepTiz Browser"));
#ifdef DEEPTIZ_VERSION
    QCoreApplication::setApplicationVersion(QStringLiteral(DEEPTIZ_VERSION));
#else
    QCoreApplication::setApplicationVersion(QStringLiteral("1.2.10"));
#endif
#if defined(Q_OS_WIN)
    SetCurrentProcessExplicitAppUserModelID(L"DeepTiz.Browser.1");
#endif
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);

    QApplication app(argc, argv);
    app.setDesktopFileName(QStringLiteral("deeptiz-browser"));
    app.setWindowIcon(QIcon(QStringLiteral(":/images/logo-64.png")));

    // Встроенные шрифты: Inter (DeepTiz), Terraria, Minecraft и коллекция OFL.
    const QString bootFont = Fonts::normalizeId(Settings::peek().value(QStringLiteral("uiFont")).toString());
    QFont font = Fonts::makeFont(bootFont, 13);
    font.setHintingPreference(QFont::PreferNoHinting);
    QApplication::setFont(font);

    QDir().mkpath(dt::dataDir());
    QStringList startupArgs = QCoreApplication::arguments();
    if (!startupArgs.isEmpty())
        startupArgs.removeFirst();

    // External apps (OAuth / "sign in with browser") invoke the browser with a URL.
    // Forward such arguments to the running instance instead of opening a second
    // process against the same Chromium profile.
    if (forwardArgsToRunningInstance(startupArgs))
        return 0;

    static QLockFile* instanceLock = new QLockFile(dt::dataDir() + QStringLiteral("/.instance.lock"));
    instanceLock->setStaleLockTime(0);
    bool anotherInstance = !instanceLock->tryLock(0);
#if defined(Q_OS_LINUX)
    if (!anotherInstance)
        anotherInstance = anotherInstanceSameProfile(dt::dataDir());
#endif
    if (anotherInstance) {
        if (forwardArgsToRunningInstance(startupArgs))
            return 0;
        const bool ru = Settings::peek().value(QStringLiteral("language")).toString() == QLatin1String("ru");
        const QString msg = ru
            ? QStringLiteral("DeepTiz Browser уже запущен.\n\nПолностью закройте все старые окна и процесс deeptiz-browser (в системном мониторе), затем запустите браузер снова.\n\nДва одновременно работающих процесса ломают общий профиль: страницы грузятся медленно, а YouTube может не загружаться.")
            : QStringLiteral("DeepTiz Browser is already running.\n\nCompletely close all old windows and the deeptiz-browser process (in the system monitor), then start the browser again.\n\nTwo concurrent processes corrupt the shared profile: pages load slowly and YouTube may not load.");
        if (qEnvironmentVariableIsSet("DEEPTIZ_TEST_NOACTIVATE"))
            std::fprintf(stderr, "[DeepTiz] another instance is already running for this profile\n");
        else
            QMessageBox::warning(nullptr, QStringLiteral("DeepTiz Browser"), msg);
        return 0;
    }

    QLocalServer* ipcServer = new QLocalServer();
    ipcServer->setSocketOptions(QLocalServer::UserAccessOption);
    const QString serverName = instanceServerName();
    QLocalServer::removeServer(serverName);
    if (!ipcServer->listen(serverName)) {
        std::fprintf(stderr, "[DeepTiz] IPC server listen failed: %s\n", qPrintable(ipcServer->errorString()));
    }

    AppCore core;
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &core, &AppCore::shutdown);
    if (ipcServer->isListening()) {
        QLocalServer* srv = ipcServer;
        QObject::connect(srv, &QLocalServer::newConnection, &core, [srv, &core]() {
            while (QLocalSocket* sock = srv->nextPendingConnection()) {
                if (!sock->waitForReadyRead(400)) {
                    sock->deleteLater();
                    continue;
                }
                QByteArray data = sock->read(65537);
                if (!data.contains('\n') && data.size() < 65537 && sock->waitForReadyRead(300))
                    data += sock->read(65537 - data.size());
                const QByteArray line = data.trimmed();
                if (line.size() <= 65536) {
                    const QJsonDocument doc = QJsonDocument::fromJson(line);
                    if (doc.isArray()) {
                        QStringList forwarded;
                        for (const QJsonValue& value : doc.array()) {
                            if (value.isString())
                                forwarded << value.toString();
                        }
                        core.openExternalArgs(forwarded);
                    }
                }
                sock->write("OK\n");
                sock->flush();
                sock->disconnectFromServer();
                sock->deleteLater();
            }
        });
    }

    core.start(startupArgs);
    return app.exec();
}
