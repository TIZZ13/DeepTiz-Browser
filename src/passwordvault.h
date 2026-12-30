#pragma once
#include <QObject>
#include <QList>
#include <QUrl>
#include <QString>
#include <functional>
class QWidget;
class Settings;
class Theme;

namespace dt {
struct LoginSummary { QString origin, user; };
struct SavedLogin {
    QString origin, user, password;
};
QString passwordOrigin(const QUrl& url);
bool validLogin(const SavedLogin& login);
QByteArray encodeLogins(const QList<SavedLogin>& entries);
bool decodeLogins(const QByteArray& data, QList<SavedLogin>& entries);

// Native credential storage. No plaintext on disk and no insecure fallback.
class PasswordVault : public QObject {
    Q_OBJECT
public:
    using Load = std::function<void(bool)>;
    explicit PasswordVault(Settings* settings, Theme* theme, QObject* parent = nullptr);
    bool enabled() const;
    bool autofill() const;
    bool hasStoredVault() const;
    void load(Load callback);
    QList<SavedLogin> forOrigin(const QString& origin) const;
    bool isSavedLogin(const SavedLogin& login) const;
    bool hasSavedAccount(const QString& origin, const QString& user) const;
    void saveLogin(const SavedLogin& login, Load callback);
    // Native settings UI only. These methods are not exposed through WebChannel.
    QList<LoginSummary> managerEntries() const;
    QString managerPassword(const QString& origin, const QString& user) const;
    void removeLogin(const QString& origin, const QString& user, Load callback);

signals:
    void entriesChanged();
private:
    void persist(const QList<SavedLogin>& entries, Load callback);
    Settings* m_settings;
    Theme* m_theme;
    QList<SavedLogin> m_entries;
    QList<Load> m_waiters;
    bool m_loading = false, m_loaded = false, m_writing = false;
};
}
