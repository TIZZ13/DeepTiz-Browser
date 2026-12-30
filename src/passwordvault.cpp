#include "passwordvault.h"
#include "settings.h"
#include "theme.h"
#include "util.h"
#include "i18n.h"
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QtConcurrent>
#include <utility>
#ifdef Q_OS_WIN
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <wincrypt.h>
#elif defined(DEEPTIZ_HAVE_LIBSECRET)
#pragma push_macro("signals")
#undef signals
#include <libsecret/secret.h>
#pragma pop_macro("signals")
#endif

namespace dt {
namespace {
constexpr qsizetype maxVault = 4 * 1024 * 1024;
QString markerPath() { return configDir() + QStringLiteral("/.password-vault-present"); }
QString encryptedPath() { return configDir() + QStringLiteral("/password-vault.dpapi"); }
struct Result { bool ok = false; QByteArray bytes; };

#ifdef DEEPTIZ_HAVE_LIBSECRET
QByteArray profileKey() { return QCryptographicHash::hash((configDir() + QLatin1Char('|') + qEnvironmentVariable("FLATPAK_ID")).toUtf8(), QCryptographicHash::Sha256).toHex(); }
const SecretSchema vaultSchema = {
    "io.github.tizz13.DeepTizBrowser.PasswordVault", SECRET_SCHEMA_NONE,
    {{"profile", SECRET_SCHEMA_ATTRIBUTE_STRING}, {nullptr, SECRET_SCHEMA_ATTRIBUTE_STRING}},
    0, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr
};
#endif

Result readProtected()
{
#ifdef Q_OS_WIN
    QFile f(encryptedPath());
    if (!f.exists()) return {true, QByteArrayLiteral("[]")};
    if (!f.open(QIODevice::ReadOnly) || f.size() > maxVault + 65536) return {};
    QByteArray encrypted = f.readAll();
    DATA_BLOB input{DWORD(encrypted.size()), reinterpret_cast<BYTE*>(encrypted.data())}, output{};
    if (!CryptUnprotectData(&input, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &output)) return {};
    Result result;
    if (output.cbData <= maxVault) result = {true, QByteArray(reinterpret_cast<const char*>(output.pbData), output.cbData)};
    SecureZeroMemory(output.pbData, output.cbData);
    LocalFree(output.pbData);
    return result;
#elif defined(DEEPTIZ_HAVE_LIBSECRET)
    GError* error = nullptr;
    const QByteArray key = profileKey();
    gchar* secret = secret_password_lookup_sync(&vaultSchema, nullptr, &error, "profile", key.constData(), nullptr);
    if (error) { g_error_free(error); if (secret) secret_password_free(secret); return {}; }
    if (!secret) return {true, QByteArrayLiteral("[]")};
    QByteArray bytes(secret);
    secret_password_free(secret);
    return bytes.size() <= maxVault ? Result{true, bytes} : Result{};
#else
    return {};
#endif
}

bool writeProtected(QByteArray bytes)
{
    if (bytes.size() > maxVault || bytes.isEmpty()) return false;
#ifdef Q_OS_WIN
    DATA_BLOB input{DWORD(bytes.size()), reinterpret_cast<BYTE*>(bytes.data())}, output{};
    bool ok = false;
    if (CryptProtectData(&input, L"DeepTiz Browser", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &output)) {
        QSaveFile f(encryptedPath());
        if (f.open(QIODevice::WriteOnly)) {
            f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
            ok = f.write(reinterpret_cast<const char*>(output.pbData), output.cbData) == output.cbData && f.commit();
        }
        LocalFree(output.pbData);
    }
    bytes.fill('\0');
    return ok;
#elif defined(DEEPTIZ_HAVE_LIBSECRET)
    GError* error = nullptr;
    const QByteArray key = profileKey();
    const bool ok = secret_password_store_sync(&vaultSchema, SECRET_COLLECTION_DEFAULT,
        "DeepTiz Browser — saved logins", bytes.constData(), nullptr, &error, "profile", key.constData(), nullptr);
    if (error) g_error_free(error);
    bytes.fill('\0');
    return ok;
#else
    return false;
#endif
}

}

QString passwordOrigin(const QUrl& url)
{
    if (!url.isValid() || url.scheme() != QLatin1String("https") || url.host().isEmpty() ||
        !url.userInfo().isEmpty()) return {};
    QUrl origin;
    origin.setScheme(QStringLiteral("https"));
    origin.setHost(url.host());
    if (url.port(443) != 443) origin.setPort(url.port());
    // FullyEncoded preserves a precise, ASCII-safe scheme/host/port identity.
    return origin.toString(QUrl::FullyEncoded);
}
bool validLogin(const SavedLogin& l)
{
    return !l.origin.isEmpty() && passwordOrigin(QUrl(l.origin)) == l.origin &&
        !l.user.trimmed().isEmpty() && l.user.size() <= 512 &&
        !l.password.isEmpty() && l.password.size() <= 4096;
}
QByteArray encodeLogins(const QList<SavedLogin>& entries)
{
    QJsonArray array;
    for (const auto& entry : entries) array.append(QJsonObject{
        {QStringLiteral("origin"),entry.origin},{QStringLiteral("user"),entry.user},
        {QStringLiteral("password"),entry.password}});
    return QJsonDocument(array).toJson(QJsonDocument::Compact);
}
bool decodeLogins(const QByteArray& data, QList<SavedLogin>& entries)
{
    if (data.size() > maxVault) return false;
    QJsonParseError err{};
    const auto doc = QJsonDocument::fromJson(data, &err);
    if (err.error != QJsonParseError::NoError || !doc.isArray() || doc.array().size() > 4096) return false;
    QList<SavedLogin> decoded;
    for (const auto& value : doc.array()) {
        if (!value.isObject()) return false;
        const auto o = value.toObject();
        SavedLogin login{o.value(QStringLiteral("origin")).toString(),o.value(QStringLiteral("user")).toString(),o.value(QStringLiteral("password")).toString()};
        if (!validLogin(login)) return false;
        decoded.append(login);
    }
    entries = std::move(decoded);
    return true;
}
PasswordVault::PasswordVault(Settings* settings, Theme* theme, QObject* parent)
    : QObject(parent), m_settings(settings), m_theme(theme) {}
bool PasswordVault::enabled() const { return m_settings && m_settings->flag(QStringLiteral("passwordManagerEnabled")); }
bool PasswordVault::autofill() const { return enabled() && m_settings->flag(QStringLiteral("passwordAutofill")); }
bool PasswordVault::hasStoredVault() const { return m_loaded || QFileInfo::exists(markerPath()) || QFileInfo::exists(encryptedPath()); }
void PasswordVault::load(Load callback)
{
    if (m_loaded) { callback(true); return; }
    m_waiters.append(std::move(callback));
    if (m_loading) return;
    m_loading = true;
    auto* watcher = new QFutureWatcher<Result>(this);
    connect(watcher, &QFutureWatcher<Result>::finished, this, [this, watcher] {
        auto result = watcher->result();
        watcher->deleteLater();
        m_loading = false;
        m_loaded = result.ok && decodeLogins(result.bytes, m_entries);
        result.bytes.fill('\0');
        auto callbacks = std::exchange(m_waiters, QList<Load>{});
        for (auto& f : callbacks) f(m_loaded);
    });
    watcher->setFuture(QtConcurrent::run(readProtected));
}
QList<SavedLogin> PasswordVault::forOrigin(const QString& origin) const
{
    QList<SavedLogin> result;
    if (!m_loaded || !enabled() || origin.isEmpty()) return result;
    for (const auto& l : m_entries) if (l.origin == origin) result.append(l);
    return result;
}
void PasswordVault::persist(const QList<SavedLogin>& entries, Load callback)
{
    if (m_writing || !m_loaded || entries.size() > 4096) { callback(false); return; }
    m_writing = true;
    auto* watcher = new QFutureWatcher<bool>(this);
    connect(watcher, &QFutureWatcher<bool>::finished, this, [this, watcher, entries, callback=std::move(callback)] {
        const bool ok = watcher->result();
        watcher->deleteLater();
        m_writing = false;
        if (ok) {
            m_entries = entries;
            // Nonsecret marker: avoid opening the system wallet on every site
            // before a user has saved their first credential.
            QSaveFile marker(markerPath());
            if (marker.open(QIODevice::WriteOnly)) {
                marker.setPermissions(QFileDevice::ReadOwner|QFileDevice::WriteOwner);
                marker.write("1"); marker.commit();
            }
            emit entriesChanged();
        }
        callback(ok);
    });
    watcher->setFuture(QtConcurrent::run(writeProtected, encodeLogins(entries)));
}
bool PasswordVault::isSavedLogin(const SavedLogin& login) const
{
    if (!m_loaded) return false;
    for(const auto& entry:m_entries)
        if(entry.origin==login.origin&&entry.user==login.user&&entry.password==login.password)return true;
    return false;
}
bool PasswordVault::hasSavedAccount(const QString& origin,const QString& user) const
{
    if(!m_loaded)return false;
    for(const auto& entry:m_entries)if(entry.origin==origin&&entry.user==user)return true;
    return false;
}
void PasswordVault::saveLogin(const SavedLogin& login,Load callback)
{
    if(!enabled()||!validLogin(login)){callback(false);return;}
    load([this,login,callback=std::move(callback)](bool opened) {
        if(!opened||!enabled()){callback(false);return;}
        if(isSavedLogin(login)){callback(true);return;}
        auto entries=m_entries;
        bool found=false;
        for(auto& entry:entries)
            if(entry.origin==login.origin&&entry.user==login.user){entry=login;found=true;break;}
        if(!found)entries.append(login);
        persist(entries,std::move(callback));
    });
}
QList<LoginSummary> PasswordVault::managerEntries() const
{
    QList<LoginSummary> result;
    if (!m_loaded) return result;
    result.reserve(m_entries.size());
    for (const auto& login : m_entries) result.append({login.origin,login.user});
    return result;
}
QString PasswordVault::managerPassword(const QString& origin, const QString& user) const
{
    if (!m_loaded || origin.isEmpty()) return {};
    for (const auto& login : m_entries)
        if (login.origin == origin && login.user == user) return login.password;
    return {};
}
void PasswordVault::removeLogin(const QString& origin, const QString& user, Load callback)
{
    if (!m_loaded || m_writing) { callback(false); return; }
    auto entries = m_entries;
    const auto removed = entries.removeIf([&](const SavedLogin& login){ return login.origin==origin && login.user==user; });
    if (!removed) { callback(false); return; }
    persist(entries, std::move(callback));
}
}
