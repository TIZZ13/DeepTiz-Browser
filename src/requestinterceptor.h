#pragma once

#include <QWebEngineUrlRequestInterceptor>

class AppCore;

class RequestInterceptor : public QWebEngineUrlRequestInterceptor
{
public:
    explicit RequestInterceptor(AppCore* core, QObject* parent = nullptr);

    void setChromeInfo(const QByteArray& major, const QByteArray& fullVersion, const QByteArray& platform = QByteArray(), const QByteArray& platformVersion = QByteArray());
    void refreshSettings();

    void interceptRequest(QWebEngineUrlRequestInfo& info) override;

private:
    AppCore* m_core = nullptr;
    QByteArray m_chromeMajor;
    QByteArray m_chromeFull;
    QByteArray m_secChUa;
    QByteArray m_fullVersionList;
    QByteArray m_platform;
    QByteArray m_platformVersion;
    bool m_adblock = true;
    bool m_blockThirdPartyRequests = false;
    bool m_httpsOnly = true;
    bool m_stripTrackingParams = true;
    bool m_sendDNT = true;
    bool m_trimReferrer = true;
};
