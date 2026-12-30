#pragma once
#include <QObject>
#include <QPointer>
#include <QUrl>
#include <QElapsedTimer>

class BrowserTab;
class QWebChannel;
class QWebEnginePage;

namespace dt {
class PasswordVault;
struct SavedLogin;
class PasswordPage : public QObject {
    Q_OBJECT
public:
    static constexpr quint32 World = 77;
    PasswordPage(BrowserTab* tab, QWebEnginePage* page, PasswordVault* vault);
    void configure(const QUrl& target);
    void detach();
    Q_INVOKABLE bool ready(const QString& origin) const;
    Q_INVOKABLE void requestFill(const QString& origin, const QString& action, const QString& token,
                                 const QString& typedUser, bool userOnly, bool focused);
    Q_INVOKABLE void submitLogin(const QString& origin, const QString& action,
                                 const QString& user, const QString& password);
    Q_INVOKABLE void stageUsername(const QString& origin, const QString& action, const QString& user);
private:
    bool trusted(const QString& origin, const QString& action) const;
    bool active() const;
    void fillLogin(const QString& origin,const QString& action,const QString& token,const SavedLogin& login,bool userOnly);
    QPointer<BrowserTab> m_tab;
    QPointer<QWebEnginePage> m_page;
    PasswordVault* m_vault;
    QWebChannel* m_channel;
    QString m_target, m_stagedUser, m_stagedOrigin, m_lastOrigin, m_lastUser;
    QElapsedTimer m_stagedClock, m_offerClock;
    bool m_choosing = false;
};
}
