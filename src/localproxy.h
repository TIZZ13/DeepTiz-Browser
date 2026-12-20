#pragma once

#include <QByteArray>
#include <QHash>
#include <QJSValue>
#include <QList>
#include <QObject>
#include <QString>

class QJSEngine;
class QTcpServer;
class QThread;

// Built-in local HTTP proxy. Chromium is pointed at this proxy so that extension
// proxy settings (PAC scripts from chrome.proxy) can be applied dynamically
// without restarting the engine.
class LocalProxy : public QObject
{
    Q_OBJECT
public:
    static LocalProxy& instance();

    // Reserve a loopback port before QApplication/Chromium flags are created.
    static void reservePort();
    static quint16 reservedPort();

    void start();
    void shutdown();

    void setPacScript(const QString& script, const QString& username, const QString& password);
    void clearProxy();
    void setManualProxy(const QString& mode, const QString& host, int port);
    void reportEndpointSuccess(const QString& host, int port);
    void reportEndpointFailure(const QString& host, int port);

    struct Endpoint {
        bool direct = true;
        QString host;
        int port = 0;
        QString user;
        QString pass;
        bool tls = false;
    };
    QList<Endpoint> routeFor(const QString& url, const QString& host, int port);

private:
    LocalProxy();
    ~LocalProxy() override;

    bool rebuildPac();
    void resetPacEngine();

    int listenFd = -1;
    QTcpServer* server = nullptr;
    QThread* m_thread = nullptr;
    QString pacScript;
    QString pacUser;
    QString pacPass;
    bool pacActive = false;
    QString manualMode;
    QString manualHost;
    int manualPort = 0;
    QJSEngine* pacEngine = nullptr;
    QJSValue pacFunc;
    QHash<QString, qint64> endpointFailUntil;
};
