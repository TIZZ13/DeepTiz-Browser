#include "requestinterceptor.h"
#include "adblocker.h"
#include "appcore.h"
#include "settings.h"
#include "util.h"

#include <QSet>
#include <QUrl>

#include <cstdio>

RequestInterceptor::RequestInterceptor(AppCore* core, QObject* parent)
    : QWebEngineUrlRequestInterceptor(parent), m_core(core)
{
    refreshSettings();
}

void RequestInterceptor::refreshSettings()
{
    if (!m_core) return;
    Settings* s = m_core->settings();
    m_adblock = s->flag(QStringLiteral("adblock"));
    m_blockThirdPartyRequests = s->flag(QStringLiteral("blockThirdPartyRequests"));
    m_httpsOnly = s->flag(QStringLiteral("httpsOnly"));
    m_stripTrackingParams = s->flag(QStringLiteral("stripTrackingParams"));
    m_sendDNT = s->flag(QStringLiteral("sendDNT"));
    m_trimReferrer = s->flag(QStringLiteral("trimReferrer"));
}

void RequestInterceptor::setChromeInfo(const QByteArray& major, const QByteArray& fullVersion,
                                       const QByteArray& platform, const QByteArray& platformVersion)
{
    if (major.isEmpty()) return;
    m_chromeMajor = major;
    m_chromeFull = fullVersion.isEmpty() ? major + ".0.0.0" : fullVersion;
    if (!platform.isEmpty()) m_platform = platform;
    if (!platformVersion.isEmpty()) m_platformVersion = platformVersion;
    m_secChUa = "\"Not=A?Brand\";v=\"24\", \"Google Chrome\";v=\"" + m_chromeMajor
                + "\", \"Chromium\";v=\"" + m_chromeMajor + "\"";
    m_fullVersionList = "\"Not=A?Brand\";v=\"24.0.0.0\", \"Google Chrome\";v=\"" + m_chromeFull
                        + "\", \"Chromium\";v=\"" + m_chromeFull + "\"";
}

void RequestInterceptor::interceptRequest(QWebEngineUrlRequestInfo& info)
{
    if (!m_core) return;
    const QUrl reqUrl = info.requestUrl();
    const QString scheme = reqUrl.scheme().toLower();
    if (scheme != QLatin1String("http") && scheme != QLatin1String("https")
        && scheme != QLatin1String("ws") && scheme != QLatin1String("wss"))
        return;

    const QUrl firstUrl = info.firstPartyUrl();
    const QString firstHost = firstUrl.host().toLower();
    const QString reqHost = reqUrl.host().toLower();
    const bool debug = qEnvironmentVariableIsSet("DEEPTIZ_DEBUG");

    // Verification frames/pages (reCAPTCHA, SmartCaptcha) must stay untouched by
    // privacy rules and redirects, otherwise the challenge can never complete.
    if (dt::isCaptchaOrChallengeUrl(reqUrl) || dt::isCaptchaOrChallengeUrl(firstUrl)) return;

    // 1. Ad / tracker blocking (top-level navigation is never blocked by ad rules)
    if (m_adblock && !m_core->isAdblockException(firstHost)
        && info.resourceType() != QWebEngineUrlRequestInfo::ResourceTypeMainFrame) {
        if (m_core->adBlocker()->shouldBlock(reqUrl, firstUrl, info.resourceType())) {
            if (debug) std::fprintf(stderr, "[DeepTiz] BLOCK %s on %s\n", qPrintable(reqUrl.toString()), qPrintable(firstHost));
            info.block(true);
            m_core->adBlocker()->recordBlocked(firstHost);
            return;
        }
    }

    // 2. Block all third-party requests
    if (m_blockThirdPartyRequests && !reqHost.isEmpty() && !firstHost.isEmpty()
        && info.resourceType() != QWebEngineUrlRequestInfo::ResourceTypeMainFrame
        && dt::baseDomain(firstHost) != dt::baseDomain(reqHost)) {
        if (debug) std::fprintf(stderr, "[DeepTiz] BLOCK-3P %s on %s\n", qPrintable(reqUrl.toString()), qPrintable(firstHost));
        info.block(true);
        m_core->adBlocker()->recordBlocked(firstHost);
        return;
    }

    // 3. HTTPS upgrade + tracking params stripping (safe methods only)
    const QString method = info.requestMethod().toUpper();
    const bool canRedirect = method == QLatin1String("GET") || method == QLatin1String("HEAD");
    if (canRedirect) {
        QUrl cleaned = reqUrl;
        bool changed = false;
        if (m_httpsOnly) {
            const QString sc = cleaned.scheme().toLower();
            if (sc == QLatin1String("http") && !dt::isLocalHost(cleaned.host())) {
                cleaned.setScheme(QStringLiteral("https"));
                if (cleaned.port() == 80) cleaned.setPort(-1);
                changed = true;
            } else if (sc == QLatin1String("ws") && !dt::isLocalHost(cleaned.host())) {
                cleaned.setScheme(QStringLiteral("wss"));
                if (cleaned.port() == 80) cleaned.setPort(-1);
                changed = true;
            }
        }
        if (m_stripTrackingParams) {
            bool stripped = false;
            const QUrl noTrack = dt::stripTrackingParams(cleaned, &stripped);
            if (stripped) {
                cleaned = noTrack;
                changed = true;
            }
        }
        if (changed) {
            if (debug) std::fprintf(stderr, "[DeepTiz] REDIRECT %s -> %s\n", qPrintable(reqUrl.toString()), qPrintable(cleaned.toString()));
            info.redirect(cleaned);
        }
    }

    // 4. Headers: DNT/GPC + referrer trimming
    if (m_sendDNT) {
        info.setHttpHeader(QByteArrayLiteral("DNT"), QByteArrayLiteral("1"));
        info.setHttpHeader(QByteArrayLiteral("Sec-GPC"), QByteArrayLiteral("1"));
    }
    // Client hints must match the Chrome User-Agent and the JS userAgentData.
    // A mismatch (especially platform-version or a missing Google Chrome brand)
    // makes Google sign-in reject the browser as "not secure".
    if (!m_secChUa.isEmpty()) {
        const QHash<QByteArray, QByteArray> hdr = info.httpHeaders();
        QSet<QByteArray> headerNames;
        for (auto it = hdr.constBegin(); it != hdr.constEnd(); ++it)
            headerNames.insert(it.key().toLower());
        auto hasHdr = [&headerNames](const char* name) {
            return headerNames.contains(QByteArray(name).toLower());
        };
        info.setHttpHeader(QByteArrayLiteral("sec-ch-ua"), m_secChUa);
        if (!m_platform.isEmpty())
            info.setHttpHeader(QByteArrayLiteral("sec-ch-ua-platform"), "\"" + m_platform + "\"");
        if (hasHdr("sec-ch-ua-mobile"))
            info.setHttpHeader(QByteArrayLiteral("sec-ch-ua-mobile"), QByteArrayLiteral("?0"));
        if (!m_platformVersion.isEmpty() && hasHdr("sec-ch-ua-platform-version"))
            info.setHttpHeader(QByteArrayLiteral("sec-ch-ua-platform-version"), "\"" + m_platformVersion + "\"");
        if (hasHdr("sec-ch-ua-arch"))
            info.setHttpHeader(QByteArrayLiteral("sec-ch-ua-arch"), QByteArrayLiteral("\"x86\""));
        if (hasHdr("sec-ch-ua-bitness"))
            info.setHttpHeader(QByteArrayLiteral("sec-ch-ua-bitness"), QByteArrayLiteral("\"64\""));
        if (hasHdr("sec-ch-ua-model"))
            info.setHttpHeader(QByteArrayLiteral("sec-ch-ua-model"), QByteArrayLiteral("\"\""));
        if (hasHdr("sec-ch-ua-wow64"))
            info.setHttpHeader(QByteArrayLiteral("sec-ch-ua-wow64"), QByteArrayLiteral("?0"));
        if (hasHdr("sec-ch-ua-form-factors"))
            info.setHttpHeader(QByteArrayLiteral("sec-ch-ua-form-factors"), QByteArrayLiteral("\"Desktop\""));
        if (hasHdr("sec-ch-ua-brand"))
            info.setHttpHeader(QByteArrayLiteral("sec-ch-ua-brand"), QByteArrayLiteral("Google Chrome"));
        if (hasHdr("sec-ch-ua-full-version"))
            info.setHttpHeader(QByteArrayLiteral("sec-ch-ua-full-version"), "\"" + m_chromeFull + "\"");
        if (hasHdr("sec-ch-ua-full-version-list"))
            info.setHttpHeader(QByteArrayLiteral("sec-ch-ua-full-version-list"), m_fullVersionList);
    }
    if (m_trimReferrer && firstUrl.isValid() && !firstUrl.host().isEmpty()
        && !reqHost.isEmpty() && !dt::sameSite(firstUrl, reqUrl)) {
        // Do not invent a referrer when Chromium or the page has already
        // suppressed it. Rewriting an absent referrer violates no-referrer
        // policies and Chromium cancels the resource.
        QByteArray received;
        const auto headers = info.httpHeaders();
        for (auto it = headers.cbegin(); it != headers.cend(); ++it) {
            if (it.key().compare(QByteArrayLiteral("Referer"), Qt::CaseInsensitive) == 0) {
                received = it.value(); break;
            }
        }
        const QUrl source = QUrl::fromEncoded(received);
        const QString sourceScheme = source.scheme().toLower();
        if (!received.isEmpty() && source.isValid() && !source.host().isEmpty()
            && (sourceScheme == QLatin1String("http") || sourceScheme == QLatin1String("https"))) {
            QUrl origin;
            origin.setScheme(sourceScheme);
            origin.setHost(source.host());
            if (source.port() > 0) origin.setPort(source.port());
            origin.setPath(QStringLiteral("/"));
            info.setHttpHeader(QByteArrayLiteral("Referer"), origin.toEncoded());
        }
    }
}
