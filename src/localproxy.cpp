#include <QtGlobal>

#if defined(Q_OS_WIN)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <winsock2.h>
#  include <ws2tcpip.h>
#else
#  include <arpa/inet.h>
#  include <netinet/in.h>
#  include <sys/socket.h>
#  include <unistd.h>
#endif

#include "localproxy.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QHash>
#include <QHostAddress>
#include <QHostInfo>
#include <QStringList>
#include <QJSEngine>
#include <QNetworkProxy>
#include <QSslSocket>
#include <QJSValue>
#include <QTimer>
#include <QTcpServer>
#include <QThread>
#include <QTcpSocket>
#include <QUrl>

#include <algorithm>
#include <cstdio>

namespace {

qintptr g_reservedFd = -1;
quint16 g_reservedPort = 0;

struct DnsCacheEntry {
    QStringList addresses;
    qint64 expiryMs = 0;
};
QHash<QString, DnsCacheEntry> g_dnsCache;

void proxyLog(const QString& msg)
{
    if (qEnvironmentVariableIsSet("DEEPTIZ_DEBUG"))
        std::fprintf(stderr, "[DeepTiz proxy] %s\n", qPrintable(msg));
}

bool splitHostPort(const QString& value, QString* host, int* port, int defaultPort)
{
    QString s = value.trimmed();
    if (s.startsWith(QLatin1Char('['))) {
        const int end = s.indexOf(QLatin1Char(']'));
        if (end < 0) return false;
        *host = s.mid(1, end - 1);
        if (s.size() > end + 1 && s.at(end + 1) == QLatin1Char(':'))
            *port = s.mid(end + 2).toInt();
        else
            *port = defaultPort;
        return !host->isEmpty() && *port > 0 && *port <= 65535;
    }
    const int colon = s.lastIndexOf(QLatin1Char(':'));
    if (colon > 0 && s.indexOf(QLatin1Char(':')) == colon) {
        *host = s.left(colon);
        *port = s.mid(colon + 1).toInt();
    } else {
        *host = s;
        *port = defaultPort;
    }
    return !host->isEmpty() && *port > 0 && *port <= 65535;
}

bool isLoopbackHost(const QString& hostIn)
{
    const QString h = hostIn.toLower();
    return h == QLatin1String("localhost") || h == QLatin1String("::1")
        || h.startsWith(QLatin1String("127."));
}

class ProxySession : public QObject
{
public:
    ProxySession(LocalProxy* proxy, QTcpSocket* client)
        : QObject(client), m_proxy(proxy), m_client(client)
    {
        m_timer = new QTimer(this);
        m_timer->setSingleShot(true);
        connect(m_timer, &QTimer::timeout, this, [this]() {
            proxyLog(QStringLiteral("timeout for %1").arg(m_targetHost));
            if (m_curEp.host.size() && !m_relay && !m_retrying) {
                if (m_proxy) m_proxy->reportEndpointFailure(m_curEp.host, m_curEp.port);
            }
            if (!tryNextAddress()) retryCurrent();
        });
        connect(m_client, &QTcpSocket::readyRead, this, [this]() { onClientData(); });
        connect(m_client, &QTcpSocket::disconnected, this, [this]() { cleanup(); });
        // Disable Nagle: a local proxy relaying small TLS/HTTP packets should
        // not add delayed-ACK stalls (especially noticeable on Windows).
        if (m_client) m_client->setSocketOption(QAbstractSocket::LowDelayOption, 1);
        if (m_client->bytesAvailable() > 0) onClientData();
    }

private:
    void cleanup()
    {
        if (m_destroyed) return;
        m_destroyed = true;
        m_finished = true;
        if (m_timer) m_timer->stop();
        if (m_up) {
            m_up->disconnect(this);
            m_up->abort();
            m_up->deleteLater();
            m_up = nullptr;
        }
        if (m_client) m_client->deleteLater();
        deleteLater();
    }

    void fail(int code, const QByteArray& reason)
    {
        if (m_finished) return;
        proxyLog(QStringLiteral("failed %1 %2 for %3 (code %4)")
                     .arg(code).arg(QString::fromLatin1(reason), m_targetHost).arg(code));
        if (m_client && m_client->state() == QAbstractSocket::ConnectedState) {
            m_client->write("HTTP/1.1 " + QByteArray::number(code) + " " + reason
                            + "\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
            m_client->disconnectFromHost();
        }
        m_finished = true;
        if (m_timer) m_timer->stop();
    }

    bool tryNextAddress()
    {
        if (m_finished || m_relay || m_retrying) return false;
        if (m_connectAddrIndex + 1 >= m_connectAddresses.size()) return false;
        ++m_connectAddrIndex;
        if (m_timer) m_timer->stop();
        if (m_up) {
            m_up->disconnect(this);
            m_up->abort();
            m_up->deleteLater();
            m_up = nullptr;
        }
        m_waitingUpstreamConnect = false;
        m_upBuf.clear();
        const quint64 attempt = ++m_attempt;
        proxyLog(QStringLiteral("trying next address %1 for %2")
                     .arg(m_connectAddresses.at(m_connectAddrIndex), m_targetHost));
        connectToAddress(attempt, m_connectAddresses.at(m_connectAddrIndex));
        return true;
    }

    void retryCurrent()
    {
        if (m_finished || m_relay || m_retrying) return;
        m_retrying = true;
        if (m_timer) m_timer->stop();
        if (m_up) {
            m_up->disconnect(this);
            m_up->abort();
            m_up->deleteLater();
            m_up = nullptr;
        }
        m_waitingUpstreamConnect = false;
        m_upBuf.clear();
        QTimer::singleShot(0, this, [this]() {
            m_retrying = false;
            tryNext();
        });
    }

    void tryNext()
    {
        if (m_finished) return;
        ++m_routeIndex;
        if (m_routeIndex >= m_routes.size()) {
            fail(502, QByteArrayLiteral("Bad Gateway"));
            return;
        }
        m_curEp = m_routes.at(m_routeIndex);
        m_curDirect = m_curEp.direct;
        m_retrying = false;
        m_waitingUpstreamConnect = false;
        m_upBuf.clear();

        QString connectHost = m_curDirect ? m_targetHost : m_curEp.host;
        int connectPort = m_curDirect ? m_targetPort : m_curEp.port;
        if (connectHost.isEmpty() || connectPort <= 0 || connectPort > 65535) {
            retryCurrent();
            return;
        }
        if (!m_curDirect && isLoopbackHost(connectHost) && connectPort == int(LocalProxy::reservedPort())) {
            proxyLog(QStringLiteral("skipping loop to self %1:%2").arg(connectHost).arg(connectPort));
            retryCurrent();
            return;
        }

        startConnection(connectHost, connectPort, m_curEp.tls);
    }

    void startConnection(const QString& connectHost, int connectPort, bool tls)
    {
        if (m_finished) return;
        const quint64 attempt = ++m_attempt;
        m_connectHost = connectHost;
        m_connectPort = connectPort;
        m_connectTls = tls;
        m_connectAddresses.clear();
        m_connectAddrIndex = -1;
        if (m_timer) m_timer->start(tls ? 4000 : 12000);

        QHostAddress literal;
        if (literal.setAddress(connectHost)) {
            m_connectAddresses.append(connectHost);
            m_connectAddrIndex = 0;
            connectToAddress(attempt, connectHost);
            return;
        }
        const QString key = connectHost.toLower();
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        const auto cached = g_dnsCache.constFind(key);
        if (cached != g_dnsCache.constEnd() && cached->expiryMs > now && !cached->addresses.isEmpty()) {
            m_connectAddresses = cached->addresses;
            m_connectAddrIndex = 0;
            connectToAddress(attempt, m_connectAddresses.first());
            return;
        }
        proxyLog(QStringLiteral("resolving %1").arg(connectHost));
        // Asynchronous DNS: QTcpSocket::connectToHost(hostname) performs a
        // blocking resolver call; doing that on the GUI thread for every new
        // domain made page/tab loads noticeably slower on Windows.
        QHostInfo::lookupHost(connectHost, this, [this, attempt, key](const QHostInfo& info) {
            if (m_finished || attempt != m_attempt) return;
            if (info.error() != QHostInfo::NoError || info.addresses().isEmpty()) {
                proxyLog(QStringLiteral("DNS lookup failed for %1: %2").arg(key, info.errorString()));
                retryCurrent();
                return;
            }
            QStringList addrs;
            for (const QHostAddress& a : info.addresses()) {
                if (a.protocol() == QAbstractSocket::IPv4Protocol) addrs.append(a.toString());
            }
            for (const QHostAddress& a : info.addresses()) {
                if (a.protocol() == QAbstractSocket::IPv6Protocol && !addrs.contains(a.toString()))
                    addrs.append(a.toString());
            }
            if (addrs.isEmpty()) {
                for (const QHostAddress& a : info.addresses()) addrs.append(a.toString());
            }
            if (addrs.isEmpty()) {
                retryCurrent();
                return;
            }
            if (g_dnsCache.size() > 512) g_dnsCache.clear();
            DnsCacheEntry entry;
            entry.addresses = addrs;
            entry.expiryMs = QDateTime::currentMSecsSinceEpoch() + 5 * 60 * 1000;
            g_dnsCache.insert(key, entry);
            m_connectAddresses = addrs;
            m_connectAddrIndex = 0;
            connectToAddress(attempt, m_connectAddresses.first());
        });
    }

    void connectToAddress(quint64 attempt, const QString& address)
    {
        if (m_finished || attempt != m_attempt) return;
        if (m_connectTls) {
            auto* ssl = new QSslSocket(this);
            ssl->setProxy(QNetworkProxy(QNetworkProxy::NoProxy));
            ssl->setSocketOption(QAbstractSocket::LowDelayOption, 1);
            m_up = ssl;
            connect(ssl, &QSslSocket::encrypted, this, [this]() { onUpstreamConnected(); });
            connect(ssl, &QSslSocket::sslErrors, this, [this](const QList<QSslError>& errors) {
                if (qEnvironmentVariableIsSet("DEEPTIZ_DEBUG") && !errors.isEmpty())
                    proxyLog(QStringLiteral("TLS error: %1").arg(errors.first().errorString()));
            });
            connect(ssl, &QTcpSocket::readyRead, this, [this]() { onUpstreamData(); });
            connect(ssl, &QTcpSocket::disconnected, this, [this]() { onUpstreamDisconnected(); });
            connect(ssl, &QTcpSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) {
                if (m_relay) {
                    if (m_client) m_client->disconnectFromHost();
                    cleanup();
                } else {
                    proxyLog(QStringLiteral("upstream TLS error for %1").arg(m_targetHost));
                    if (!tryNextAddress()) {
                        if (m_proxy && !m_curDirect) m_proxy->reportEndpointFailure(m_curEp.host, m_curEp.port);
                        retryCurrent();
                    }
                }
            });
            proxyLog(QStringLiteral("connecting %1 %2:%3 -> HTTPS %4:%5 (%6)")
                         .arg(m_isConnect ? QStringLiteral("CONNECT") : QStringLiteral("HTTP"),
                              m_targetHost).arg(m_targetPort).arg(m_connectHost).arg(m_connectPort).arg(address));
            ssl->connectToHostEncrypted(address, quint16(m_connectPort), m_connectHost);
        } else {
            auto* sock = new QTcpSocket(this);
            // Never send our own upstream connections through the application proxy
            // (which points back to this local proxy).
            sock->setProxy(QNetworkProxy(QNetworkProxy::NoProxy));
            sock->setSocketOption(QAbstractSocket::LowDelayOption, 1);
            m_up = sock;
            connect(sock, &QTcpSocket::connected, this, [this]() { onUpstreamConnected(); });
            connect(sock, &QTcpSocket::readyRead, this, [this]() { onUpstreamData(); });
            connect(sock, &QTcpSocket::disconnected, this, [this]() { onUpstreamDisconnected(); });
            connect(sock, &QTcpSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) {
                if (m_relay) {
                    if (m_client) m_client->disconnectFromHost();
                    cleanup();
                } else {
                    proxyLog(QStringLiteral("upstream error for %1").arg(m_targetHost));
                    if (!tryNextAddress()) {
                        if (m_proxy && !m_curDirect) m_proxy->reportEndpointFailure(m_curEp.host, m_curEp.port);
                        retryCurrent();
                    }
                }
            });
            proxyLog(QStringLiteral("connecting %1 %2:%3 -> %4:%5 (%6)")
                         .arg(m_isConnect ? QStringLiteral("CONNECT") : QStringLiteral("HTTP"),
                              m_targetHost).arg(m_targetPort).arg(m_connectHost).arg(m_connectPort).arg(address));
            sock->connectToHost(address, quint16(m_connectPort));
        }
    }

    bool parseHeader(const QByteArray& head)
    {
        const int lineEnd = head.indexOf("\r\n");
        const QByteArray firstLine = lineEnd >= 0 ? head.left(lineEnd) : head;
        const QList<QByteArray> parts = firstLine.split(' ');
        if (parts.size() < 3) return false;
        m_method = QString::fromLatin1(parts.at(0)).toUpper();
        const QString rawTarget = QString::fromLatin1(parts.at(1));
        m_rawTarget = rawTarget;
        m_version = parts.at(2);

        if (m_method == QLatin1String("CONNECT")) {
            m_isConnect = true;
            if (!splitHostPort(rawTarget, &m_targetHost, &m_targetPort, 443)) return false;
            m_url = QStringLiteral("https://%1:%2/").arg(m_targetHost).arg(m_targetPort);
            return true;
        }

        m_isConnect = false;
        QString scheme = QStringLiteral("http");
        QString host = m_targetHost;
        int port = 0;
        if (rawTarget.startsWith(QLatin1String("http://"), Qt::CaseInsensitive)
            || rawTarget.startsWith(QLatin1String("https://"), Qt::CaseInsensitive)) {
            const QUrl u(rawTarget);
            scheme = u.scheme().toLower();
            host = u.host();
            port = u.port(scheme == QLatin1String("https") ? 443 : 80);
        } else {
            const QByteArray hostHeader = headerValue(head, "host");
            QString h;
            splitHostPort(QString::fromLatin1(hostHeader), &h, &port, 80);
            if (!h.isEmpty()) host = h;
            else port = 80;
        }
        if (host.isEmpty()) return false;
        if (port <= 0) port = scheme == QLatin1String("https") ? 443 : 80;
        m_targetHost = host;
        m_targetPort = port;
        m_url = QStringLiteral("%1://%2:%3/").arg(scheme, host).arg(port);
        return true;
    }

    static QByteArray headerValue(const QByteArray& head, const QByteArray& name)
    {
        const QByteArray lowerName = name.toLower() + ':';
        const QList<QByteArray> lines = head.split('\n');
        for (int i = 1; i < lines.size(); ++i) {
            QByteArray line = lines.at(i);
            if (line.endsWith('\r')) line.chop(1);
            if (line.toLower().startsWith(lowerName))
                return line.mid(lowerName.size()).trimmed();
        }
        return {};
    }

    QByteArray withProxyAuth(QByteArray head, const LocalProxy::Endpoint& ep) const
    {
        if (ep.user.isEmpty() && ep.pass.isEmpty()) return head;
        const QByteArray creds = (ep.user + QLatin1Char(':') + ep.pass).toUtf8().toBase64();
        const QByteArray hdr = "Proxy-Authorization: Basic " + creds + "\r\n";
        if (head.endsWith("\r\n\r\n"))
            head.insert(head.size() - 2, hdr);
        else if (head.endsWith("\r\n"))
            head += hdr;
        else
            head += "\r\n" + hdr;
        return head;
    }

    QByteArray buildForwardHead(bool direct, const LocalProxy::Endpoint& ep) const
    {
        QByteArray head = m_header;
        if (!direct) {
            // Upstream proxies expect absolute-form request targets. Chromium
            // already sends those when configured to use a proxy.
            QByteArray out;
            const int lineEnd = head.indexOf("\r\n");
            const QByteArray firstLine = lineEnd >= 0 ? head.left(lineEnd) : head;
            const QList<QByteArray> parts = firstLine.split(' ');
            QByteArray target = parts.size() > 1 ? parts.at(1) : m_rawTarget.toLatin1();
            if (!target.startsWith("http://") && !target.startsWith("https://")) {
                const QByteArray hostHeader = headerValue(head, "host");
                const QByteArray authority = hostHeader.isEmpty() ? m_targetHost.toLatin1() : hostHeader;
                target = "http://" + authority + (target.startsWith('/') ? target : ("/" + target));
            }
            const QByteArray first = (parts.size() >= 3 ? parts.at(0) + " " + target + " " + parts.at(2)
                                                       : m_method.toLatin1() + " " + target) + "\r\n";
            out = first + head.mid(lineEnd >= 0 ? lineEnd + 2 : head.size());
            return withProxyAuth(out, ep);
        }
        // Direct origin: rewrite absolute-form target to origin-form.
        if (m_rawTarget.startsWith(QLatin1String("http://"), Qt::CaseInsensitive)
            || m_rawTarget.startsWith(QLatin1String("https://"), Qt::CaseInsensitive)) {
            const QUrl u(m_rawTarget);
            QByteArray path = u.path(QUrl::FullyEncoded).toUtf8();
            if (path.isEmpty()) path = "/";
            if (u.hasQuery()) path += '?' + u.query(QUrl::FullyEncoded).toUtf8();
            const int lineEnd = head.indexOf("\r\n");
            QByteArray first = m_method.toLatin1() + " " + path + " " + m_version + "\r\n";
            head = first + head.mid(lineEnd >= 0 ? lineEnd + 2 : head.size());
        }
        return head;
    }

    void onClientData()
    {
        if (m_finished || !m_client) return;
        const QByteArray chunk = m_client->readAll();
        if (m_relay) {
            if (m_up && m_up->state() == QAbstractSocket::ConnectedState) m_up->write(chunk);
            return;
        }
        if (!m_headerDone) {
            m_buf += chunk;
            const int idx = m_buf.indexOf("\r\n\r\n");
            if (idx < 0) {
                if (m_buf.size() > 64 * 1024) fail(431, QByteArrayLiteral("Request Header Fields Too Large"));
                return;
            }
            m_header = m_buf.left(idx + 4);
            m_pending = m_buf.mid(idx + 4);
            m_buf.clear();
            if (!parseHeader(m_header)) {
                fail(400, QByteArrayLiteral("Bad Request"));
                return;
            }
            m_headerDone = true;
            m_routes = m_proxy->routeFor(m_url, m_targetHost, m_targetPort);
            if (m_routes.isEmpty()) {
                LocalProxy::Endpoint direct;
                direct.direct = true;
                m_routes.append(direct);
            }
            m_routeIndex = -1;
            tryNext();
        } else if (!chunk.isEmpty()) {
            m_pending += chunk;
        }
    }

    void onUpstreamConnected()
    {
        if (m_finished || !m_up || !m_client) return;
        if (!m_isConnect) {
            if (m_timer) m_timer->stop();
            m_up->write(buildForwardHead(m_curDirect, m_curEp));
            if (!m_pending.isEmpty()) {
                m_up->write(m_pending);
                m_pending.clear();
            }
            m_relay = true;
            if (m_proxy && !m_curDirect) m_proxy->reportEndpointSuccess(m_curEp.host, m_curEp.port);
            proxyLog(QStringLiteral("http %1 via %2")
                         .arg(m_targetHost, m_curDirect ? QStringLiteral("DIRECT")
                                                        : QStringLiteral("%1:%2").arg(m_curEp.host).arg(m_curEp.port)));
            return;
        }
        if (m_curDirect) {
            if (m_timer) m_timer->stop();
            m_client->write("HTTP/1.1 200 Connection Established\r\nProxy-Agent: DeepTiz\r\n\r\n");
            m_relay = true;
            if (!m_pending.isEmpty()) {
                m_up->write(m_pending);
                m_pending.clear();
            }
            proxyLog(QStringLiteral("CONNECT %1:%2 via DIRECT").arg(m_targetHost).arg(m_targetPort));
            return;
        }
        const QByteArray target = (m_targetHost.contains(QLatin1Char(':'))
                                       ? QStringLiteral("[%1]").arg(m_targetHost)
                                       : m_targetHost).toUtf8()
                                  + ':' + QByteArray::number(m_targetPort);
        QByteArray req = "CONNECT " + target + " HTTP/1.1\r\nHost: " + target + "\r\n";
        req = withProxyAuth(req + "Proxy-Connection: keep-alive\r\n\r\n", m_curEp);
        m_up->write(req);
        m_waitingUpstreamConnect = true;
        m_upBuf.clear();
        if (m_timer) m_timer->start(4000);
    }

    void onUpstreamData()
    {
        if (m_finished || !m_up) return;
        const QByteArray data = m_up->readAll();
        if (m_waitingUpstreamConnect) {
            m_upBuf += data;
            const int idx = m_upBuf.indexOf("\r\n\r\n");
            if (idx < 0) {
                if (m_upBuf.size() > 64 * 1024) {
                    m_waitingUpstreamConnect = false;
                    retryCurrent();
                }
                return;
            }
            const QByteArray head = m_upBuf.left(idx + 4);
            const QByteArray rest = m_upBuf.mid(idx + 4);
            m_upBuf.clear();
            m_waitingUpstreamConnect = false;
            const int sp = head.indexOf(' ');
            const QByteArray status = sp >= 0 ? head.mid(sp + 1, 3) : QByteArray();
            if (status == "200") {
                if (m_timer) m_timer->stop();
                m_client->write("HTTP/1.1 200 Connection Established\r\nProxy-Agent: DeepTiz\r\n\r\n");
                if (!rest.isEmpty()) m_client->write(rest);
                m_relay = true;
                if (m_proxy && !m_curDirect) m_proxy->reportEndpointSuccess(m_curEp.host, m_curEp.port);
                if (!m_pending.isEmpty()) {
                    m_up->write(m_pending);
                    m_pending.clear();
                }
                proxyLog(QStringLiteral("CONNECT %1:%2 via %3:%4")
                             .arg(m_targetHost).arg(m_targetPort).arg(m_curEp.host).arg(m_curEp.port));
            } else {
                proxyLog(QStringLiteral("upstream CONNECT rejected: %1").arg(QString::fromLatin1(head.left(80))));
                if (m_proxy && !m_curDirect) m_proxy->reportEndpointFailure(m_curEp.host, m_curEp.port);
                retryCurrent();
            }
            return;
        }
        if (m_relay && m_client) m_client->write(data);
    }

    void onUpstreamDisconnected()
    {
        if (m_finished) return;
        if (m_relay) {
            if (m_client) m_client->disconnectFromHost();
            cleanup();
        } else {
            retryCurrent();
        }
    }

    LocalProxy* m_proxy = nullptr;
    QTcpSocket* m_client = nullptr;
    QTcpSocket* m_up = nullptr;
    QTimer* m_timer = nullptr;

    QByteArray m_buf;
    QByteArray m_header;
    QByteArray m_pending;
    QByteArray m_upBuf;
    QList<LocalProxy::Endpoint> m_routes;
    LocalProxy::Endpoint m_curEp;
    int m_routeIndex = -1;
    bool m_curDirect = true;
    bool m_headerDone = false;
    bool m_isConnect = false;
    bool m_relay = false;
    bool m_waitingUpstreamConnect = false;
    bool m_retrying = false;
    bool m_finished = false;
    bool m_destroyed = false;
    quint64 m_attempt = 0;
    QString m_connectHost;
    int m_connectPort = 0;
    bool m_connectTls = false;
    QStringList m_connectAddresses;
    int m_connectAddrIndex = -1;

    QString m_method;
    QByteArray m_version;
    QString m_rawTarget;
    QString m_url;
    QString m_targetHost;
    int m_targetPort = 0;
};

const char* kPacHelpers = R"JS(
var __dtDns = {};
function dnsDomainIs(host, domain) {
  return host.length >= domain.length && host.substring(host.length - domain.length) === domain;
}
function isPlainHostName(host) { return host.indexOf('.') === -1; }
function localHostOrDomainIs(host, hostdom) {
  return host === hostdom || hostdom.indexOf(host + '.') === 0;
}
function dnsDomainLevels(host) { return host.split('.').length - 1; }
function dnsResolve(host) { return host; }
function isResolvable(host) { return true; }
function myIpAddress() { return '127.0.0.1'; }
function shExpMatch(str, shexp) {
  var re = '^' + String(shexp).replace(/[.+^${}()|[\]\\]/g, '\\$&')
      .replace(/\*/g, '.*').replace(/\?/g, '.') + '$';
  try { return new RegExp(re).test(str); } catch (e) { return false; }
}
function __dtIp4(ip) {
  var m = /^(\d{1,3})\.(\d{1,3})\.(\d{1,3})\.(\d{1,3})$/.exec(ip);
  if (!m) return null;
  var a = +m[1], b = +m[2], c = +m[3], d = +m[4];
  if (a > 255 || b > 255 || c > 255 || d > 255) return null;
  return (((a << 24) >>> 0) + (b << 16) + (c << 8) + d) >>> 0;
}
function isInNet(host, pattern, mask) {
  var h = __dtIp4(host), p = __dtIp4(pattern), m = __dtIp4(mask);
  if (h === null || p === null || m === null) return false;
  return ((h & m) >>> 0) === ((p & m) >>> 0);
}
function isInNetEx(host, prefix) {
  var h = String(host).toLowerCase();
  if (h.indexOf(':') < 0) return false;
  if (prefix === 'fc00::/7' || prefix.indexOf('fc') === 0 && prefix.indexOf('/7') > 0)
    return h.indexOf('fc') === 0 || h.indexOf('fd') === 0;
  if (prefix === 'fe80::/10' || prefix.indexOf('fe80') === 0)
    return /^fe[89ab]/.test(h);
  return false;
}
function weekdayRange() { return true; }
function dateRange() { return true; }
function timeRange() { return true; }
function alert() {}
)JS";

} // namespace

LocalProxy& LocalProxy::instance()
{
    // Intentionally leaked: the proxy object lives in its own worker thread and
    // must not be destroyed after QCoreApplication/event loop teardown.
    static LocalProxy* proxy = new LocalProxy();
    return *proxy;
}

LocalProxy::LocalProxy() = default;
LocalProxy::~LocalProxy() = default;

void LocalProxy::reservePort()
{
    if (g_reservedFd >= 0 && g_reservedPort != 0) return;
#if defined(Q_OS_WIN)
    WSADATA wsa{};
    WSAStartup(MAKEWORD(2, 2), &wsa);
    SOCKET fd = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (fd == INVALID_SOCKET) return;
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = 0;
    if (::bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0
        || ::listen(fd, 64) != 0) {
        ::closesocket(fd);
        return;
    }
    int len = sizeof(addr);
    if (::getsockname(fd, reinterpret_cast<sockaddr*>(&addr), &len) != 0) {
        ::closesocket(fd);
        return;
    }
    g_reservedFd = static_cast<qintptr>(fd);
    g_reservedPort = ntohs(addr.sin_port);
#else
    int fd = ::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return;
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = 0;
    if (::bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0
        || ::listen(fd, 64) != 0) {
        ::close(fd);
        return;
    }
    socklen_t len = sizeof(addr);
    if (::getsockname(fd, reinterpret_cast<sockaddr*>(&addr), &len) != 0) {
        ::close(fd);
        return;
    }
    g_reservedFd = fd;
    g_reservedPort = ntohs(addr.sin_port);
#endif
}

quint16 LocalProxy::reservedPort()
{
    return g_reservedPort;
}

void LocalProxy::start()
{
    if (m_thread) return;
    m_thread = new QThread();
    m_thread->setObjectName(QStringLiteral("DeepTizLocalProxy"));
    moveToThread(m_thread);
    m_thread->start();
    QMetaObject::invokeMethod(this, [this]() {
        if (server) return;
        if (g_reservedFd < 0) reservePort();
        server = new QTcpServer(this);
        bool bound = false;
        if (g_reservedFd >= 0) {
            bound = server->setSocketDescriptor(g_reservedFd);
            if (bound) g_reservedFd = -1;
        }
        if (!bound && !server->listen(QHostAddress::LocalHost, g_reservedPort)) {
            proxyLog(QStringLiteral("failed to start local proxy: %1").arg(server->errorString()));
            return;
        }
        connect(server, &QTcpServer::newConnection, this, [this]() {
            while (server && server->hasPendingConnections()) {
                QTcpSocket* client = server->nextPendingConnection();
                if (!client) continue;
                client->setParent(server);
                new ProxySession(this, client);
            }
        });
        proxyLog(QStringLiteral("listening on 127.0.0.1:%1").arg(server->serverPort()));
    }, Qt::QueuedConnection);
}

void LocalProxy::shutdown()
{
    if (!m_thread) return;
    if (QThread::currentThread() == m_thread) {
        g_dnsCache.clear();
        if (server) { server->close(); delete server; server = nullptr; }
        resetPacEngine();
        return;
    }
    QMetaObject::invokeMethod(this, [this]() {
        g_dnsCache.clear();
        if (server) {
            server->close();
            delete server;
            server = nullptr;
        }
        resetPacEngine();
    }, Qt::BlockingQueuedConnection);
    m_thread->quit();
    m_thread->wait(3000);
    delete m_thread;
    m_thread = nullptr;
}

void LocalProxy::resetPacEngine()
{
    pacFunc = QJSValue();
    if (pacEngine) {
        delete pacEngine;
        pacEngine = nullptr;
    }
}

bool LocalProxy::rebuildPac()
{
    resetPacEngine();
    if (!pacActive || pacScript.trimmed().isEmpty()) return false;
    pacEngine = new QJSEngine();
    const QJSValue helpers = pacEngine->evaluate(QString::fromLatin1(kPacHelpers));
    if (helpers.isError()) {
        proxyLog(QStringLiteral("PAC helpers error: %1").arg(helpers.toString()));
        resetPacEngine();
        return false;
    }
    const QJSValue result = pacEngine->evaluate(pacScript);
    if (result.isError()) {
        proxyLog(QStringLiteral("PAC script error: %1").arg(result.toString()));
        resetPacEngine();
        return false;
    }
    pacFunc = pacEngine->globalObject().property(QStringLiteral("FindProxyForURL"));
    if (!pacFunc.isCallable()) {
        proxyLog(QStringLiteral("PAC script has no FindProxyForURL"));
        resetPacEngine();
        return false;
    }
    return true;
}

void LocalProxy::setPacScript(const QString& script, const QString& username, const QString& password)
{
    if (m_thread && QThread::currentThread() != m_thread) {
        QMetaObject::invokeMethod(this, [this, script, username, password]() {
            setPacScript(script, username, password);
        }, Qt::QueuedConnection);
        return;
    }
    if (script.trimmed().isEmpty()) {
        clearProxy();
        return;
    }
    if (pacActive && pacFunc.isCallable() && script == pacScript
        && username == pacUser && password == pacPass) {
        return;
    }
    pacScript = script;
    pacUser = username;
    pacPass = password;
    pacActive = true;
    const bool ok = rebuildPac();
    proxyLog(QStringLiteral("PAC set (%1 bytes, auth=%2, ok=%3)")
                 .arg(script.size()).arg(pacUser.isEmpty() ? 0 : 1).arg(ok ? 1 : 0));
}

void LocalProxy::clearProxy()
{
    if (m_thread && QThread::currentThread() != m_thread) {
        QMetaObject::invokeMethod(this, [this]() { clearProxy(); }, Qt::QueuedConnection);
        return;
    }
    if (!pacActive && pacScript.isEmpty() && !pacEngine) return;
    pacActive = false;
    pacScript.clear();
    pacUser.clear();
    pacPass.clear();
    resetPacEngine();
    proxyLog(QStringLiteral("PAC cleared"));
}

void LocalProxy::setManualProxy(const QString& mode, const QString& host, int port)
{
    if (m_thread && QThread::currentThread() != m_thread) {
        QMetaObject::invokeMethod(this, [this, mode, host, port]() {
            setManualProxy(mode, host, port);
        }, Qt::QueuedConnection);
        return;
    }
    manualMode = mode;
    manualHost = host.trimmed();
    manualPort = port;
}

void LocalProxy::reportEndpointSuccess(const QString& host, int port)
{
    endpointFailUntil.remove(QStringLiteral("%1:%2").arg(host).arg(port));
}

void LocalProxy::reportEndpointFailure(const QString& host, int port)
{
    if (host.isEmpty() || port <= 0) return;
    endpointFailUntil.insert(QStringLiteral("%1:%2").arg(host).arg(port),
                             QDateTime::currentMSecsSinceEpoch() + 5 * 60 * 1000);
}

QList<LocalProxy::Endpoint> LocalProxy::routeFor(const QString& url, const QString& host, int port)
{
    Q_UNUSED(port);
    QList<Endpoint> out;
    if (isLoopbackHost(host)) {
        Endpoint direct;
        direct.direct = true;
        out.append(direct);
        return out;
    }
    if (pacActive && pacFunc.isCallable() && pacEngine) {
        const QJSValueList args = { QJSValue(url), QJSValue(host) };
        const QJSValue res = pacFunc.call(args);
        if (!res.isError()) {
            QString value = res.toString().trimmed();
            if (value.isEmpty()) value = QStringLiteral("DIRECT");
            const QStringList parts = value.split(QLatin1Char(';'), Qt::SkipEmptyParts);
            for (QString part : parts) {
                part = part.trimmed();
                if (part.isEmpty()) continue;
                if (part.compare(QLatin1String("DIRECT"), Qt::CaseInsensitive) == 0) {
                    Endpoint direct;
                    direct.direct = true;
                    out.append(direct);
                    continue;
                }
                QString token = part;
                bool useTls = false;
                const int sp = token.indexOf(QLatin1Char(' '));
                if (sp > 0) {
                    const QString scheme = token.left(sp).toUpper();
                    if (scheme == QLatin1String("PROXY") || scheme == QLatin1String("HTTPS")
                        || scheme == QLatin1String("HTTP") || scheme == QLatin1String("SOCKS")
                        || scheme == QLatin1String("SOCKS5")) {
                        useTls = scheme == QLatin1String("HTTPS");
                        token = token.mid(sp + 1).trimmed();
                    } else if (scheme == QLatin1String("DIRECT")) {
                        Endpoint direct;
                        direct.direct = true;
                        out.append(direct);
                        continue;
                    }
                }
                QString ph;
                int pp = 0;
                if (!splitHostPort(token, &ph, &pp, 0)) continue;
                Endpoint ep;
                ep.direct = false;
                ep.host = ph;
                ep.port = pp;
                ep.tls = useTls;
                if (!pacUser.isEmpty() || !pacPass.isEmpty()) {
                    ep.user = pacUser;
                    ep.pass = pacPass;
                }
                out.append(ep);
            }
        } else {
            proxyLog(QStringLiteral("PAC FindProxyForURL error: %1").arg(res.toString()));
        }
    }
    if (out.size() > 1) {
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        std::stable_sort(out.begin(), out.end(), [&](const Endpoint& a, const Endpoint& b) {
            const bool af = !a.direct && endpointFailUntil.value(QStringLiteral("%1:%2").arg(a.host).arg(a.port), 0) > now;
            const bool bf = !b.direct && endpointFailUntil.value(QStringLiteral("%1:%2").arg(b.host).arg(b.port), 0) > now;
            return !af && bf;
        });
    }
    if (out.isEmpty() && manualMode == QLatin1String("http") && !manualHost.isEmpty()
        && manualPort > 0 && manualPort <= 65535) {
        if (!(isLoopbackHost(manualHost) && manualPort == int(reservedPort()))) {
            Endpoint ep;
            ep.direct = false;
            ep.host = manualHost;
            ep.port = manualPort;
            out.append(ep);
        }
    }
    if (out.isEmpty()) {
        Endpoint direct;
        direct.direct = true;
        out.append(direct);
    }
    return out;
}
