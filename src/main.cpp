#include "appcore.h"
#include "settings.h"
#include "fonts.h"
#include "localproxy.h"

#include <QApplication>
#include <QFont>
#include <QFontDatabase>
#include <QIcon>
#include <QWebEngineUrlScheme>
#if !defined(Q_OS_WIN)
#  include <sys/stat.h>
#else
#  include <qt_windows.h>
#  include <shobjidl.h>
#endif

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
    LocalProxy::reservePort();
    Settings::setInternalProxyPort(LocalProxy::reservedPort());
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
    QCoreApplication::setApplicationVersion(QStringLiteral("1.1.5"));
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
    Fonts::ensureLoaded();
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
