#include "requestinterceptor.h"
#include "adblocker.h"
#include "appcore.h"
#include "settings.h"
#include "util.h"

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

void RequestInterceptor::setChromeInfo(const QByteArray& major, const QByteArray& fullVersion)
{
    if (major.isEmpty()) return;
    m_chromeMajor = major;
    m_chromeFull = fullVersion.isEmpty() ? major + ".0.0.0" : fullVersion;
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
    auto isCaptchaPart = [](const QUrl& u) {
        const QString h = u.host().toLower();
        const QString p = u.path().toLower();
        return h.contains(QLatin1String("captcha")) || h.contains(QLatin1String("recaptcha"))
               || p.contains(QLatin1String("captcha")) || p.contains(QLatin1String("recaptcha"))
               || p.contains(QLatin1String("sorry"));
    };
    if (isCaptchaPart(reqUrl) || isCaptchaPart(firstUrl)) return;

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
    const bool canRedirect = method == QLatin1String("GET") || method == QLatin1String("HEAD")
                             || info.navigationType() != QWebEngineUrlRequestInfo::NavigationTypeFormSubmitted;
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
    if (!m_secChUa.isEmpty()) {
        const QHash<QByteArray, QByteArray> hdr = info.httpHeaders();
        info.setHttpHeader(QByteArrayLiteral("sec-ch-ua"), m_secChUa);
        if (hdr.contains(QByteArrayLiteral("sec-ch-ua-brand")))
            info.setHttpHeader(QByteArrayLiteral("sec-ch-ua-brand"), QByteArrayLiteral("Google Chrome"));
        if (hdr.contains(QByteArrayLiteral("sec-ch-ua-full-version")))
            info.setHttpHeader(QByteArrayLiteral("sec-ch-ua-full-version"), "\"" + m_chromeFull + "\"");
        if (hdr.contains(QByteArrayLiteral("sec-ch-ua-full-version-list")))
            info.setHttpHeader(QByteArrayLiteral("sec-ch-ua-full-version-list"), m_fullVersionList);
    }
    if (m_trimReferrer && firstUrl.isValid() && !firstUrl.host().isEmpty()
        && !reqHost.isEmpty() && !dt::sameSite(firstUrl, reqUrl)) {
        QString origin = firstUrl.scheme() + QStringLiteral("://") + firstUrl.host();
        if (firstUrl.port() > 0 && firstUrl.port() != 80 && firstUrl.port() != 443)
            origin += QLatin1Char(':') + QString::number(firstUrl.port());
        origin += QLatin1Char('/');
        info.setHttpHeader(QByteArrayLiteral("Referer"), origin.toUtf8());
    }
}
