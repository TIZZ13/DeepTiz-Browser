#pragma once

#include <QHash>
#include <QJsonObject>
#include <QNetworkCookie>
#include <QObject>
#include <QString>

#include <functional>

class AppCore;
class QWebEngineProfile;
class QWebEngineScript;
class InternalSchemeHandler;
class RequestInterceptor;

namespace GoogleAuthFix {
QString searchNidValue();
QNetworkCookie makeSearchNid();
}

class BrowserContext : public QObject
{
    Q_OBJECT
public:
    BrowserContext(AppCore* core, bool privateMode, QObject* parent = nullptr);
    ~BrowserContext() override;

    void refreshFromSettings();
    // Удаляет только авторизационные cookies Google/YouTube, сохраняя NID/поиск/Яндекс.
    void clearGoogleAuthCookies(std::function<void()> done);
    // Убирает конфликтующие __Secure-ENID/NID и ставит проверенный NID поиска.
    void repairGoogleSearchCookies(std::function<void()> done);
    void loadKnownCookies();
    void refreshTypingScript();
    QString typingUpdateScript() const;
    void refreshFontScript();
    QString fontUpdateScript() const;
    int knownCookieCount() const { return m_knownCookies.size(); }

    QWebEngineProfile* profile() const { return m_profile; }
    bool isPrivate() const { return m_private; }

private:
    void applyUserAgent();
    void applySettings();
    void applyScripts();
    void installAntiFingerprintScript();
    void installChromeCompatScript();
    void installTypingScript();
    QJsonObject typingConfig() const;
    void installFontScript();
    QJsonObject fontConfig() const;

    AppCore* m_core = nullptr;
    bool m_private = false;
    QWebEngineProfile* m_profile = nullptr;
    InternalSchemeHandler* m_handler = nullptr;
    RequestInterceptor* m_interceptor = nullptr;
    QString m_cleanDefaultUa;
    QString m_chromeMajor;
    QString m_chromeFull;
    QString m_lastStealthKey;
    QString m_lastAntiKey;
    QString m_lastTypingKey;
    QString m_lastFontKey;
    quint32 m_fpSeed = 0;
    QHash<QString, QNetworkCookie> m_knownCookies;
};
