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
#include <QElapsedTimer>
#include <QPointer>
#include <QThread>
#include <QTimer>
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
#include <memory>
#if defined(Q_OS_LINUX)
#include <unistd.h>
#endif
#if !defined(Q_OS_WIN)
#  include <sys/stat.h>
#  if defined(Q_OS_LINUX)
#    include <sys/un.h>
#  endif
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
// A clean simultaneous invocation can appear in /proc before either process
// holds the profile lock. Elect the earlier process deterministically; newer
// launchers retry the lock/IPC instead of both rejecting each other.
static quint64 processStartTicks(qint64 pid)
{
    QFile stat(QStringLiteral("/proc/%1/stat").arg(pid));
    if (!stat.open(QIODevice::ReadOnly)) return 0;
    const QByteArray line = stat.readAll();
    const qsizetype close = line.lastIndexOf(')');
    if (close < 0) return 0;
    // Field 22 (starttime), after field 2's parenthesized comm.
    const QList<QByteArray> fields = line.mid(close + 1).simplified().split(' ');
    bool ok = false;
    const quint64 value = fields.value(19).toULongLong(&ok);
    return ok ? value : 0;
}

// An AppImage's supervising runtime may inherit the stable launcher
// basename in /proc/comm (notably a DEB symlink named deeptiz-browser).
// It owns no Chromium profile and must not be elected as a browser owner.
static bool isAppImageRuntime(const QString& path)
{
    QFile executable(path);
    if (!executable.open(QIODevice::ReadOnly)) return false;
    const QByteArray ident = executable.read(11);
    return ident.size() == 11 && ident.startsWith("\x7f" "ELF")
        && ident.at(8) == 'A' && ident.at(9) == 'I' && ident.at(10) == 2;
}

static bool isCurrentAppImageParent(qint64 pid)
{
    if (pid != qint64(getppid())) return false;
    const QString image = qEnvironmentVariable("APPIMAGE");
    const QString appdir = QFileInfo(qEnvironmentVariable("APPDIR")).canonicalFilePath();
    const QString self = QFileInfo(QCoreApplication::applicationFilePath()).canonicalFilePath();
    // The fallback covers kernels that restrict inspecting the parent's exe.
    // Only the immediate launcher of this verified AppImage extraction/mount
    // is excluded; real profile owners still have to pass QLockFile/IPC.
    return QFileInfo(image).isAbsolute() && !appdir.isEmpty()
        && self.startsWith(appdir + QLatin1Char('/')) && isAppImageRuntime(image);
}

static bool anotherInstanceSameProfile(const QString& dataDirPath)
{
    const qint64 selfPid = QCoreApplication::applicationPid();
    const quint64 selfStart = processStartTicks(selfPid);
    const QString selfName = QFileInfo(QCoreApplication::applicationFilePath()).fileName();
    const QDir proc(QStringLiteral("/proc"));
    const QStringList entries = proc.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    const QString selfDir = QDir::cleanPath(dataDirPath);
    const QString selfCanonical = QFileInfo(selfDir).canonicalFilePath();
    for (const QString& id : entries) {
        bool ok = false;
        const qint64 pid = id.toLongLong(&ok);
        if (!ok || pid <= 0 || pid == selfPid)
            continue;
        QFile comm(QStringLiteral("/proc/%1/comm").arg(id));
        if (!comm.open(QIODevice::ReadOnly))
            continue;
        const QString commName = QString::fromUtf8(comm.readAll()).trimmed();
        // AppRun is the actual Qt executable's comm name in a mounted or
        // extracted AppImage. Resolve its exe before treating it as DeepTiz.
        if (commName != selfName && commName != QLatin1String("AppRun"))
            continue;
        const QString procExe = QStringLiteral("/proc/%1/exe").arg(id);
        QString executable = QFileInfo(procExe).symLinkTarget();
        if (commName != selfName && executable.isEmpty()) continue;
        // Linux reports an executable replaced on disk with this suffix; an
        // older actual browser is still a valid owner until its lock is gone.
        if (executable.endsWith(QLatin1String(" (deleted)"))) executable.chop(10);
        if ((!executable.isEmpty() && QFileInfo(executable).fileName() != selfName)
            || isAppImageRuntime(procExe) || isCurrentAppImageParent(pid))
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
        // The current Linux profile is rooted at HOME (not XDG_DATA_HOME).
        // Keep checking the old XDG-derived location as well for compatibility.
        const QStringList otherDirs = {
            QDir::cleanPath(home + QStringLiteral("/.local/share/deeptiz-browser")),
            xdgData.isEmpty() ? QString() : QDir::cleanPath(xdgData + QStringLiteral("/deeptiz-browser"))
        };
        bool sameProfile = false;
        for (const QString& otherDir : otherDirs) {
            if (otherDir.isEmpty()) continue;
            if (selfDir == otherDir) { sameProfile = true; break; }
            if (!selfCanonical.isEmpty()) {
                const QString otherCanonical = QFileInfo(otherDir).canonicalFilePath();
                if (!otherCanonical.isEmpty() && selfCanonical == otherCanonical) {
                    sameProfile = true;
                    break;
                }
            }
        }
        if (!sameProfile) continue;
        const quint64 otherStart = processStartTicks(pid);
        if (!selfStart || !otherStart || otherStart < selfStart
            || (otherStart == selfStart && pid < selfPid))
            return true;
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

// The wire protocol is a bounded JSON array followed by one newline, and a
// single exact acknowledgement line. Once write() is called the outcome may
// be uncertain; never resend or start a second profile owner in that case.
namespace {
constexpr qsizetype MaxPayloadBytes = 32768;
constexpr qsizetype MaxFrameBytes = MaxPayloadBytes + 1;
enum class ForwardStatus {
    Confirmed, NoListener, RetryConnection, ConnectionError,
    TooLarge, Rejected, DeliveryUnconfirmed
};
struct ForwardResult {
    ForwardStatus status;
    QString detail;
};

static ForwardResult forwardArgsToRunningInstance(const QStringList& args)
{
    const QString serverName = instanceServerName();
#if defined(Q_OS_LINUX)
    // An unusually long XDG_RUNTIME_DIR cannot have a filesystem AF_UNIX
    // listener. Preserve the old lock-only first launch fallback; do not
    // mistake an impossible endpoint name for a live owner.
    if (QFile::encodeName(serverName).size() >= qsizetype(sizeof(sockaddr_un{}.sun_path)))
        return {ForwardStatus::NoListener, QStringLiteral("IPC endpoint path too long")};
#endif
    QLocalSocket socket;
    socket.setReadBufferSize(8);
    socket.connectToServer(serverName);
    if (socket.state() != QLocalSocket::ConnectedState && !socket.waitForConnected(300)) {
        const auto error = socket.error();
        if (error == QLocalSocket::ServerNotFoundError || error == QLocalSocket::ConnectionRefusedError)
            return {ForwardStatus::NoListener, socket.errorString()};
        if (error == QLocalSocket::SocketTimeoutError || error == QLocalSocket::PeerClosedError)
            return {ForwardStatus::RetryConnection, socket.errorString()};
        return {ForwardStatus::ConnectionError, socket.errorString()};
    }
    QJsonArray array;
    for (const QString& arg : args) array.append(arg);
    QByteArray payload = QJsonDocument(array).toJson(QJsonDocument::Compact);
    if (payload.size() > MaxPayloadBytes)
        return {ForwardStatus::TooLarge, QString()};
    payload.append('\n');

    QElapsedTimer delivery;
    delivery.start();
    constexpr qint64 DeliveryTimeoutMs = 3000;
    const auto remaining = [&delivery]() {
        return int(qMax<qint64>(0, DeliveryTimeoutMs - delivery.elapsed()));
    };
    if (socket.write(payload) != payload.size())
        return {ForwardStatus::DeliveryUnconfirmed, socket.errorString()};
    while (socket.bytesToWrite() > 0) {
        const int timeout = remaining();
        if (timeout <= 0 || (!socket.waitForBytesWritten(timeout) && socket.bytesToWrite() > 0))
            return {ForwardStatus::DeliveryUnconfirmed, socket.errorString()};
    }

    QByteArray ack;
    const QByteArray accepted("OK\n"), rejected("ERR\n");
    for (;;) {
        if (socket.bytesAvailable() > 0)
            ack += socket.read(5 - ack.size());
        if (!accepted.startsWith(ack) && !rejected.startsWith(ack))
            return {ForwardStatus::DeliveryUnconfirmed, QStringLiteral("invalid IPC acknowledgement")};
        if (ack == accepted || ack == rejected) {
            if (socket.bytesAvailable() > 0)
                return {ForwardStatus::DeliveryUnconfirmed, QStringLiteral("extra IPC acknowledgement data")};
            socket.disconnectFromServer();
            return {ack == accepted ? ForwardStatus::Confirmed : ForwardStatus::Rejected, QString()};
        }
        const int timeout = remaining();
        if (timeout <= 0 || socket.state() == QLocalSocket::UnconnectedState)
            return {ForwardStatus::DeliveryUnconfirmed, QStringLiteral("IPC acknowledgement timeout/disconnect")};
        if (!socket.waitForReadyRead(timeout) && socket.bytesAvailable() == 0)
            return {ForwardStatus::DeliveryUnconfirmed, QStringLiteral("IPC acknowledgement timeout/disconnect")};
    }
}

static int startupProblem(const QString& russian, const QString& english, const QString& detail = {})
{
    const QVariantMap settings = Settings::peek();
    const bool ru = settings.value(QStringLiteral("language")).toString() == QLatin1String("ru");
    QString msg = ru ? russian : english;
    if (!detail.isEmpty()) msg += QStringLiteral("\n\n") + detail;
    std::fprintf(stderr, "[DeepTiz] startup IPC: %s\n", qPrintable(english));
    if (!detail.isEmpty()) std::fprintf(stderr, "[DeepTiz] startup IPC detail: %s\n", qPrintable(detail));
    if (!qEnvironmentVariableIsSet("DEEPTIZ_TEST_NOACTIVATE")) {
        const QString bootFont = Fonts::normalizeId(settings.value(QStringLiteral("uiFont")).toString());
        QApplication::setFont(Fonts::makeFont(bootFont, 13));
        QMessageBox::warning(nullptr, QStringLiteral("DeepTiz Browser"), msg);
    }
    return 1;
}

struct IncomingFrame {
    QByteArray bytes;
    bool complete = false;
};

// Non-blocking, one frame per connection: an incomplete or malformed local
// request must not stall the browser UI or receive a success acknowledgement.
static void receiveInstanceArgs(QLocalSocket* sock, AppCore& core, const bool& accepting)
{
    sock->setReadBufferSize(MaxFrameBytes + 1);
    auto state = std::make_shared<IncomingFrame>();
    auto* deadline = new QTimer(sock);
    deadline->setSingleShot(true);
    deadline->setInterval(1500);
    QObject::connect(sock, &QLocalSocket::disconnected, sock, &QObject::deleteLater);
    QObject::connect(deadline, &QTimer::timeout, sock, [sock, state]() {
        state->complete = true;
        sock->abort();
        sock->deleteLater();
    });
    const auto readFrame = [sock, deadline, state, &core, &accepting]() {
        if (state->complete) return;
        state->bytes += sock->read(MaxFrameBytes + 1 - state->bytes.size());
        const qsizetype newline = state->bytes.indexOf('\n');
        if (newline < 0 && state->bytes.size() <= MaxFrameBytes) return;
        state->complete = true;
        deadline->stop();
        bool valid = accepting && newline >= 0 && newline == state->bytes.size() - 1
            && newline <= MaxPayloadBytes && sock->bytesAvailable() == 0;
        QStringList forwarded;
        if (valid) {
            QJsonParseError err{};
            const QJsonDocument doc = QJsonDocument::fromJson(state->bytes.left(newline), &err);
            valid = err.error == QJsonParseError::NoError && doc.isArray();
            if (valid) {
                for (const QJsonValue& value : doc.array()) {
                    if (!value.isString()) { valid = false; break; }
                    forwarded << value.toString();
                }
            }
        }
        const QPointer<QLocalSocket> guard(sock);
        if (valid) core.openExternalArgs(forwarded);
        if (!guard) return;
        const QByteArray response = valid ? QByteArrayLiteral("OK\n") : QByteArrayLiteral("ERR\n");
        if (sock->state() != QLocalSocket::ConnectedState || sock->write(response) != response.size()) {
            sock->abort();
            sock->deleteLater();
        } else {
            // Let Qt flush the small reply before closing; disconnected deletes
            // the socket. Bound even an abnormal peer's disconnect handling.
            deadline->start();
            sock->flush();
            sock->disconnectFromServer();
        }
    };
    QObject::connect(sock, &QLocalSocket::readyRead, &core, readFrame);
    deadline->start();
    readFrame(); // Bytes may already be buffered before newConnection is handled.
}
} // namespace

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
    QCoreApplication::setApplicationVersion(QStringLiteral("1.2.11"));
#endif
#if defined(Q_OS_WIN)
    SetCurrentProcessExplicitAppUserModelID(L"DeepTiz.Browser.1");
#endif
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);

    QApplication app(argc, argv);
    app.setDesktopFileName(QStringLiteral("deeptiz-browser"));
    app.setWindowIcon(QIcon(QStringLiteral(":/images/logo-64.png")));

    // AppCore applies the selected font before constructing any browser
    // window. Avoid initializing the font database on a forwarded invocation.
    if (!QDir().mkpath(dt::dataDir()))
        return startupProblem(
            QStringLiteral("Не удалось открыть папку профиля DeepTiz. Проверьте права доступа и свободное место."),
            QStringLiteral("DeepTiz could not open its profile directory. Check permissions and available space."));
    QStringList startupArgs = QCoreApplication::arguments();
    if (!startupArgs.isEmpty())
        startupArgs.removeFirst();

    // External apps (OAuth / links) may start while the first process is
    // constructing its core or releasing the profile during shutdown.
    // Retry only before any payload was attempted. The lock protects the
    // Chromium profile until both IPC and AppCore have been destroyed.
    QLockFile instanceLock(dt::dataDir() + QStringLiteral("/.instance.lock"));
    instanceLock.setStaleLockTime(0);
    QElapsedTimer startupWait;
    startupWait.start();
    constexpr qint64 StartupWaitMs = 5000;
    bool profileBusy = false;
    for (;;) {
        const ForwardResult result = forwardArgsToRunningInstance(startupArgs);
        switch (result.status) {
        case ForwardStatus::Confirmed:
            return 0;
        case ForwardStatus::DeliveryUnconfirmed:
            return startupProblem(
                QStringLiteral("DeepTiz не подтвердил получение запроса. Возможно, браузер занят или завис. Ссылка могла уже открыться; повторно запрос не отправлен. Второй процесс не запущен."),
                QStringLiteral("DeepTiz did not acknowledge the request. The browser may be busy or unresponsive. The link may already have opened; the request was not resent. A second process was not started."),
                result.detail);
        case ForwardStatus::TooLarge:
        case ForwardStatus::Rejected:
            return startupProblem(
                QStringLiteral("Запущенный DeepTiz не принял параметры запуска. Второй процесс не запущен."),
                QStringLiteral("The running DeepTiz browser did not accept the startup arguments. A second process was not started."));
        case ForwardStatus::ConnectionError:
            return startupProblem(
                QStringLiteral("Не удалось подключиться к локальному каналу DeepTiz. Проверьте права доступа и состояние браузера."),
                QStringLiteral("DeepTiz could not connect to its local IPC endpoint. Check permissions and the browser state."),
                result.detail);
        case ForwardStatus::NoListener:
        case ForwardStatus::RetryConnection:
            break;
        }
        if (instanceLock.tryLock(0)) {
            profileBusy = false;
#if defined(Q_OS_LINUX)
            profileBusy = anotherInstanceSameProfile(dt::dataDir());
#endif
            if (!profileBusy && result.status == ForwardStatus::NoListener) break;
            // Do not unlink a possibly live IPC socket after a connection
            // timeout, nor take the profile from an earlier live process.
            instanceLock.unlock();
        } else {
            if (instanceLock.error() != QLockFile::LockFailedError) {
                return startupProblem(
                    QStringLiteral("Не удалось заблокировать профиль DeepTiz. Проверьте права доступа к папке профиля и свободное место."),
                    QStringLiteral("DeepTiz could not lock its profile directory. Check profile permissions and available space."));
            }
            profileBusy = true;
        }
        const qint64 left = StartupWaitMs - startupWait.elapsed();
        if (left <= 0) {
            if (profileBusy) {
                return startupProblem(
                    QStringLiteral("DeepTiz уже запущен или ещё завершает работу, но не отвечает на локальные запросы. Дождитесь закрытия браузера. Если он не реагирует, проверьте процесс deeptiz-browser в системном мониторе."),
                    QStringLiteral("DeepTiz is already running or shutting down, but did not respond to local requests. Wait for the browser to close. If it is unresponsive, check the deeptiz-browser process in your system monitor."));
            }
            return startupProblem(
                QStringLiteral("Истекло время подключения к локальному каналу DeepTiz. Второй процесс не запущен."),
                QStringLiteral("Timed out connecting to the DeepTiz local IPC endpoint. A second process was not started."),
                result.detail);
        }
        QThread::msleep(static_cast<unsigned long>(qMin<qint64>(120, left)));
    }

    AppCore core;
    bool accepting = true;
    QLocalServer ipcServer;
    ipcServer.setSocketOptions(QLocalServer::UserAccessOption);
    const QString serverName = instanceServerName();
    // Only the lock holder, after checking the old live-owner guard and a
    // definitively absent listener, is allowed to remove a stale endpoint.
    QLocalServer::removeServer(serverName);
    if (!ipcServer.listen(serverName)) {
        std::fprintf(stderr, "[DeepTiz] IPC server listen failed: %s\n", qPrintable(ipcServer.errorString()));
    } else {
        QObject::connect(&ipcServer, &QLocalServer::newConnection, &core, [&ipcServer, &core, &accepting]() {
            while (QLocalSocket* sock = ipcServer.nextPendingConnection()) {
                if (!accepting) { sock->abort(); sock->deleteLater(); continue; }
                receiveInstanceArgs(sock, core, accepting);
            }
        });
    }
    // Stop taking new requests before core.shutdown; keep the lock until the
    // server and core are fully destroyed (reverse declaration order).
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &ipcServer, [&ipcServer, &accepting]() {
        accepting = false;
        ipcServer.close();
        const auto sockets = ipcServer.findChildren<QLocalSocket*>();
        for (QLocalSocket* sock : sockets) sock->abort();
    });
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &core, &AppCore::shutdown);

    core.start(startupArgs);
    return app.exec();
}
