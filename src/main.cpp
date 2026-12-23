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
#include <QSaveFile>
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QWebEngineUrlScheme>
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
    Settings::applyChromiumFlags(boot);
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
    QCoreApplication::setApplicationVersion(QStringLiteral("1.2.6"));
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

    AppCore core;
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &core, &AppCore::shutdown);

    QStringList args = QCoreApplication::arguments();
    if (!args.isEmpty()) args.removeFirst();
    core.start(args);
    return app.exec();
}
