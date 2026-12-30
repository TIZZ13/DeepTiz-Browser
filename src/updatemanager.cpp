#include "updatepolicy.h"
#include "updatemanager.h"
#include "appcore.h"
#include "i18n.h"
#include "settings.h"
#include "util.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <QVersionNumber>

#if defined(Q_OS_WIN)
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#  include <softpub.h>
#  include <wintrust.h>
#endif

namespace {

constexpr qint64 kMaxUpdateBytes = 350LL * 1024 * 1024;

QString phaseName(UpdateManager::Phase phase)
{
    switch (phase) {
    case UpdateManager::Phase::Idle: return QStringLiteral("idle");
    case UpdateManager::Phase::Checking: return QStringLiteral("checking");
    case UpdateManager::Phase::UpToDate: return QStringLiteral("up_to_date");
    case UpdateManager::Phase::Available: return QStringLiteral("available");
    case UpdateManager::Phase::Downloading: return QStringLiteral("downloading");
    case UpdateManager::Phase::Ready: return QStringLiteral("ready");
    case UpdateManager::Phase::Error: return QStringLiteral("error");
    case UpdateManager::Phase::Disabled: return QStringLiteral("disabled");
    }
    return QStringLiteral("idle");
}

QString shellQuote(const QString& s)
{
    QString out = s;
    out.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
    return QLatin1Char('\'') + out + QLatin1Char('\'');
}

enum class AuthenticodeState { Valid, Unsigned, Invalid };

#if defined(Q_OS_WIN)
AuthenticodeState checkAuthenticode(const QString& path)
{
    const QString nativePath = QDir::toNativeSeparators(path);
    const std::wstring wide = nativePath.toStdWString();
    WINTRUST_FILE_INFO fileInfo{};
    fileInfo.cbStruct = sizeof(fileInfo);
    fileInfo.pcwszFilePath = wide.c_str();
    WINTRUST_DATA data{};
    data.cbStruct = sizeof(data);
    data.dwUIChoice = WTD_UI_NONE;
    data.fdwRevocationChecks = WTD_REVOKE_NONE;
    data.dwUnionChoice = WTD_CHOICE_FILE;
    data.pFile = &fileInfo;
    data.dwStateAction = WTD_STATEACTION_VERIFY;
    data.dwProvFlags = WTD_SAFER_FLAG;
    GUID action = WINTRUST_ACTION_GENERIC_VERIFY_V2;
    const LONG result = WinVerifyTrust(nullptr, &action, &data);
    data.dwStateAction = WTD_STATEACTION_CLOSE;
    WinVerifyTrust(nullptr, &action, &data);
    if (result == ERROR_SUCCESS) return AuthenticodeState::Valid;
    // Official release installers are currently unsigned; allow them after the
    // SHA256SUMS check above. A present but tampered/invalid signature still fails.
    // TRUST_E_NOSIGNATURE, TRUST_E_SUBJECT_FORM_UNKNOWN, TRUST_E_PROVIDER_UNKNOWN,
    // ERROR_FILE_NOT_FOUND (no signer info) mean "no signature present".
    const LONG r = result;
    if (r == static_cast<LONG>(0x800B0100L)
        || r == static_cast<LONG>(0x800B0003L)
        || r == static_cast<LONG>(0x800B0001L)
        || r == static_cast<LONG>(0x80070002L)) {
        return AuthenticodeState::Unsigned;
    }
    return AuthenticodeState::Invalid;
}
#else
AuthenticodeState checkAuthenticode(const QString&)
{
    return AuthenticodeState::Valid;
}
#endif

QUrl customReleaseSource()
{
    return QUrl(qEnvironmentVariable("DEEPTIZ_UPDATE_URL").trimmed());
}
void protectUpdateReply(QNetworkReply* reply, const QString& tag={},const QString& name={})
{
    const QUrl custom=customReleaseSource();
    QObject::connect(reply,&QNetworkReply::redirected,reply,[reply,custom,tag,name](const QUrl& url){
        const QUrl target=reply->url().resolved(url);
        const bool ok=name.isEmpty()?dt::allowedReleaseMetadata(target,custom)
                                    :dt::allowedReleaseRedirect(target,tag,name,custom);
        if (ok) emit reply->redirectAllowed();
        else reply->abort();
    });
}
void boundUpdateReply(QNetworkReply* reply,qint64 maximum)
{
    reply->setReadBufferSize(maximum+1);
    QObject::connect(reply,&QIODevice::readyRead,reply,[reply,maximum]{
        if (reply->bytesAvailable()>maximum) reply->abort();
    });
}

#if !defined(Q_OS_WIN)
bool isFlatpakInstall()
{
    return qEnvironmentVariableIsSet("FLATPAK_ID") || QFileInfo::exists(QStringLiteral("/.flatpak-info"));
}

QString appImagePath()
{
    return qEnvironmentVariable("APPIMAGE").trimmed();
}

bool replaceExecutable(const QString& candidate, const QString& exePath, QString* error)
{
    const QString newPath = exePath + QStringLiteral(".new");
    const QString oldPath = exePath + QStringLiteral(".old");
    QFile::remove(newPath);
    QFile::remove(oldPath);
    if (!QFile::copy(candidate, newPath)) {
        if (error) *error = QStringLiteral("Не удалось подготовить новый бинарник.");
        return false;
    }
    QFile::setPermissions(newPath, QFile::permissions(exePath) | QFileDevice::ReadOwner
        | QFileDevice::WriteOwner | QFileDevice::ExeOwner | QFileDevice::ReadUser | QFileDevice::ExeUser);
    if (!QFile::rename(exePath, oldPath)) {
        QFile::remove(newPath);
        if (error) *error = QStringLiteral("Не удалось заменить файл браузера.");
        return false;
    }
    if (!QFile::rename(newPath, exePath)) {
        QFile::rename(oldPath, exePath);
        QFile::remove(newPath);
        if (error) *error = QStringLiteral("Не удалось заменить файл браузера.");
        return false;
    }
    QFile::remove(oldPath);
    return true;
}
#endif


#if !defined(Q_OS_WIN)
bool applyPortableLinuxUpdate(const QString& archivePath, QString* error)
{
    const QString exePath = QFileInfo(QCoreApplication::applicationFilePath()).canonicalFilePath();
    if (exePath.isEmpty() || !QFileInfo::exists(exePath)) {
        if (error) *error = QStringLiteral("Не найден исполняемый файл браузера.");
        return false;
    }
    if (!QFileInfo(exePath).isWritable()) {
        if (error) *error = QStringLiteral("Нет прав на запись файла браузера.");
        return false;
    }
    QTemporaryDir tmpDir(QDir::tempPath() + QStringLiteral("/deeptiz-update-XXXXXX"));
    if (!tmpDir.isValid()) {
        if (error) *error = QStringLiteral("Не удалось создать временный каталог обновления.");
        return false;
    }
    const QString tmpRoot = QFileInfo(tmpDir.path()).canonicalFilePath();
    auto extractMember = [&](const QString& member) {
        QProcess tar;
        tar.setProcessChannelMode(QProcess::MergedChannels);
        tar.start(QStringLiteral("tar"), { QStringLiteral("--no-same-owner"),
            QStringLiteral("--no-same-permissions"), QStringLiteral("-xzf"), archivePath,
            QStringLiteral("-C"), tmpDir.path(), member });
        return tar.waitForStarted(5000) && tar.waitForFinished(60000)
            && tar.exitStatus() == QProcess::NormalExit && tar.exitCode() == 0;
    };
    if (!extractMember(QStringLiteral("./usr/bin/deeptiz-browser"))) {
        QDir(tmpDir.path()).removeRecursively();
        QDir().mkpath(tmpDir.path());
        if (!extractMember(QStringLiteral("usr/bin/deeptiz-browser"))) {
            if (error) *error = QStringLiteral("Не удалось распаковать архив обновления.");
            return false;
        }
    }
    const QString candidate = QDir(tmpDir.path()).filePath(QStringLiteral("usr/bin/deeptiz-browser"));
    const QFileInfo ci(candidate);
    const QString canonical = ci.canonicalFilePath();
    if (!ci.exists() || ci.isSymLink() || !ci.isFile() || tmpRoot.isEmpty()
        || !canonical.startsWith(tmpRoot + QLatin1Char('/'))
        || ci.size() < 1024 * 1024) {
        if (error) *error = QStringLiteral("В архиве обновления нет бинарника браузера.");
        return false;
    }
    return replaceExecutable(canonical, exePath, error);
}

bool applyAppImageUpdate(const QString& imagePath, QString* error)
{
    const QString targetRaw = appImagePath();
    const QFileInfo targetInfo(targetRaw);
    const QString target = targetInfo.canonicalFilePath();
    if (targetRaw.isEmpty() || target.isEmpty() || !targetInfo.exists() || !targetInfo.isFile()) {
        if (error) *error = QStringLiteral("Не найден файл AppImage браузера.");
        return false;
    }
    if (!QFileInfo(target).isWritable()) {
        if (error) *error = QStringLiteral("Нет прав на запись файла AppImage.");
        return false;
    }
    const QFileInfo src(imagePath);
    if (!src.exists() || !src.isFile() || src.size() < 1024 * 1024) {
        if (error) *error = QStringLiteral("Повреждённый файл обновления AppImage.");
        return false;
    }
    return replaceExecutable(src.canonicalFilePath(), target, error);
}
#endif


} // namespace

UpdateManager::UpdateManager(AppCore* core, QObject* parent)
    : QObject(parent), m_core(core)
{
    m_nam = new QNetworkAccessManager(this);
    m_timer = new QTimer(this);
    int intervalSecs = 6 * 3600;
    bool ok = false;
    const int envSecs = qEnvironmentVariableIntValue("DEEPTIZ_UPDATE_INTERVAL_SECS", &ok);
    if (ok && envSecs > 0) intervalSecs = envSecs;
    m_timer->setInterval(intervalSecs * 1000);
    connect(m_timer, &QTimer::timeout, this, [this]() { checkForUpdates(false); });
}

UpdateManager::~UpdateManager()
{
    shutdown();
}

void UpdateManager::shutdown()
{
    if (m_timer) m_timer->stop();
    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
        m_reply->deleteLater();
        m_reply = nullptr;
    }
    if (m_downloadFile) {
        m_downloadFile->close();
        delete m_downloadFile;
        m_downloadFile = nullptr;
    }
    m_downloading = false;
}

void UpdateManager::start()
{
#if !defined(Q_OS_WIN)
    if (isFlatpakInstall()) {
        setState(Phase::Disabled, I18n::t(QStringLiteral("Скачайте новую версию Flatpak из релиза или обновите приложение через его настроенный репозиторий.")));
        return;
    }
#endif
    const bool enabled = !m_core || !m_core->settings() || m_core->settings()->flag(QStringLiteral("autoUpdate"));
    if (!enabled) {
        setState(Phase::Disabled, I18n::t(QStringLiteral("Автоматические обновления отключены.")));
        return;
    }
    int delayMs = 8000;
    bool ok = false;
    const int envDelay = qEnvironmentVariableIntValue("DEEPTIZ_UPDATE_INITIAL_DELAY_MS", &ok);
    if (ok && envDelay >= 0) delayMs = envDelay;
    QTimer::singleShot(delayMs, this, [this]() {
        if (m_core && m_core->settings() && !m_core->settings()->flag(QStringLiteral("autoUpdate"))) {
            setState(Phase::Disabled, I18n::t(QStringLiteral("Автоматические обновления отключены.")));
            return;
        }
        checkForUpdates(false);
    });
    if (m_timer) m_timer->start();
}

quint32 UpdateManager::versionCode(const QString& version)
{
    const QVersionNumber v = QVersionNumber::fromString(QString(version).trimmed().remove(QRegularExpression(QStringLiteral("^[vV]"))));
    if (v.isNull()) return 0;
    const int major = qMax(0, v.majorVersion());
    const int minor = qMax(0, v.minorVersion());
    const int patch = v.segmentCount() > 2 ? qMax(0, v.segmentAt(2)) : 0;
    if (major > 4000 || minor > 999 || patch > 999) return 0;
    return static_cast<quint32>(major) * 1000000u + static_cast<quint32>(minor) * 1000u + static_cast<quint32>(patch);
}

QVariantMap UpdateManager::state() const
{
    QVariantMap s;
    s[QStringLiteral("phase")] = phaseName(m_phase);
    s[QStringLiteral("status")] = m_status;
    s[QStringLiteral("error")] = m_error;
    s[QStringLiteral("version")] = QCoreApplication::applicationVersion();
    s[QStringLiteral("latestVersion")] = m_latestVersion;
    s[QStringLiteral("releaseUrl")] = m_releaseUrl;
    s[QStringLiteral("assetName")] = m_assetName;
    s[QStringLiteral("received")] = m_received;
    s[QStringLiteral("total")] = m_total;
    s[QStringLiteral("progress")] = (m_total > 0) ? int((m_received * 100) / m_total) : 0;
    s[QStringLiteral("canInstall")] = (m_phase == Phase::Ready);
    s[QStringLiteral("systemInstall")] = isSystemInstall();
#if !defined(Q_OS_WIN)
    s[QStringLiteral("appImage")] = !appImagePath().isEmpty();
    s[QStringLiteral("flatpak")] = isFlatpakInstall();
#endif
    s[QStringLiteral("autoUpdate")] = m_core && m_core->settings() ? m_core->settings()->flag(QStringLiteral("autoUpdate")) : true;
    return s;
}

void UpdateManager::setState(Phase phase, const QString& status, const QString& error)
{
    m_phase = phase;
    m_status = status;
    m_error = error;
    emit statusChanged(state());
}

void UpdateManager::checkForUpdates(bool userInitiated)
{
#if !defined(Q_OS_WIN)
    if (isFlatpakInstall()) {
        setState(Phase::Disabled, I18n::t(QStringLiteral("Скачайте новую версию Flatpak из релиза или обновите приложение через его настроенный репозиторий.")));
        return;
    }
#endif
    if (m_phase == Phase::Checking || m_downloading) return;
    if (m_phase == Phase::Ready && !userInitiated) return;
    if (!userInitiated && m_core && m_core->settings()
        && !m_core->settings()->flag(QStringLiteral("autoUpdate"))) {
        setState(Phase::Disabled, I18n::t(QStringLiteral("Автоматические обновления отключены.")));
        return;
    }
    m_userInitiated = userInitiated;
    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
        m_reply->deleteLater();
        m_reply = nullptr;
    }
    QString url = qEnvironmentVariable("DEEPTIZ_UPDATE_URL").trimmed();
    if (url.isEmpty())
        url = QStringLiteral("https://api.github.com/repos/TIZZ13/DeepTiz-Browser/releases/latest");
    if (!dt::allowedReleaseMetadata(QUrl(url),customReleaseSource())) {
        setState(Phase::Error, QString(), I18n::t(QStringLiteral("Некорректный ответ сервера обновлений.")));
        return;
    }
    QNetworkRequest req{ QUrl(url) };
    req.setRawHeader("Accept", "application/vnd.github+json");
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  QStringLiteral("DeepTiz-Browser/%1").arg(QCoreApplication::applicationVersion()));
    req.setTransferTimeout(30000);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::UserVerifiedRedirectPolicy);
    setState(Phase::Checking, I18n::t(QStringLiteral("Проверка обновлений…")));
    QNetworkReply* reply = m_nam->get(req);
    protectUpdateReply(reply); boundUpdateReply(reply,2*1024*1024);
    m_reply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply]() { onReleaseReply(reply); });
}

void UpdateManager::onReleaseReply(QNetworkReply* reply)
{
    if (!reply) return;
    const QNetworkReply::NetworkError netError = reply->error();
    const QString netErrorText = reply->errorString();
    const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const qint64 contentLength = reply->header(QNetworkRequest::ContentLengthHeader).toLongLong();
    if (contentLength > 2 * 1024 * 1024 || reply->bytesAvailable() > 2 * 1024 * 1024) {
        if (m_reply == reply) m_reply = nullptr;
        reply->deleteLater();
        setState(Phase::Error, QString(), I18n::t(QStringLiteral("Некорректный ответ сервера обновлений.")));
        return;
    }
    const QByteArray data = reply->readAll();
    if (m_reply == reply) m_reply = nullptr;
    reply->deleteLater();
    if (netError != QNetworkReply::NoError) {
        setState(Phase::Error, QString(),
                 I18n::t(QStringLiteral("Не удалось проверить обновления: %1")).arg(netErrorText));
        return;
    }
    if (httpStatus != 0 && (httpStatus < 200 || httpStatus >= 300)) {
        setState(Phase::Error, QString(),
                 I18n::t(QStringLiteral("Не удалось проверить обновления: HTTP %1")).arg(httpStatus));
        return;
    }
    QJsonParseError jerr{};
    const QJsonDocument doc = QJsonDocument::fromJson(data, &jerr);
    if (jerr.error != QJsonParseError::NoError || !doc.isObject()) {
        setState(Phase::Error, QString(), I18n::t(QStringLiteral("Некорректный ответ сервера обновлений.")));
        return;
    }
    const QJsonObject release = doc.object();
    const QString tag = release.value(QStringLiteral("tag_name")).toString().trimmed();
    if (!dt::updateTag(tag) || release.value(QStringLiteral("draft")).toBool() || release.value(QStringLiteral("prerelease")).toBool()) {
        setState(Phase::Error, QString(), I18n::t(QStringLiteral("В ответе сервера нет версии релиза.")));
        return;
    }
    m_latestTag = tag;
    m_latestVersion = tag;
    if (m_latestVersion.startsWith(QLatin1Char('v'), Qt::CaseInsensitive)) m_latestVersion.remove(0, 1);
    m_release = release;
    m_releaseUrl = release.value(QStringLiteral("html_url")).toString();
    const quint32 currentCode = versionCode(QCoreApplication::applicationVersion());
    const quint32 latestCode = versionCode(m_latestVersion);
    if (latestCode == 0 || latestCode <= currentCode) {
        m_latestVersion.clear();
        setState(Phase::UpToDate, I18n::t(QStringLiteral("У вас последняя версия (%1)")).arg(QCoreApplication::applicationVersion()));
        return;
    }
    const QJsonArray assets = release.value(QStringLiteral("assets")).toArray();
    m_checksumsUrl.clear();
    for (const QJsonValue& v : assets) {
        const QJsonObject a = v.toObject();
        if (a.value(QStringLiteral("name")).toString() == QLatin1String("SHA256SUMS")) {
            const QString url=a.value(QStringLiteral("browser_download_url")).toString();
            if (!m_checksumsUrl.isEmpty() || !dt::allowedReleaseAsset(QUrl(url),tag,QStringLiteral("SHA256SUMS"),customReleaseSource())) {
                setState(Phase::Error,QString(),I18n::t(QStringLiteral("Некорректный ответ сервера обновлений.")));
                return;
            }
            m_checksumsUrl=url;
        }
    }
    QString assetName, assetUrl, err;
    if (!selectAsset(release, &assetName, &assetUrl, &err) || assetUrl.isEmpty()) {
        setState(Phase::Error, QString(), err.isEmpty() ? I18n::t(QStringLiteral("В релизе нет подходящего файла обновления.")) : err);
        return;
    }
    m_assetName = assetName;
    m_assetUrl = assetUrl;
    if (m_checksumsUrl.isEmpty()) {
        setState(Phase::Error, QString(), I18n::t(QStringLiteral("В релизе нет контрольных сумм (SHA256SUMS) — обновление отклонено.")));
        return;
    }
    beginDownload();
}

bool UpdateManager::selectAsset(const QJsonObject& release, QString* name, QString* url, QString* error) const
{
    if (!name || !url) return false;
    name->clear();
    url->clear();
    const QJsonArray assets = release.value(QStringLiteral("assets")).toArray();
    for (const QJsonValue& v : assets) {
        const QJsonObject a = v.toObject();
        const QString n = a.value(QStringLiteral("name")).toString();
        const QString u = a.value(QStringLiteral("browser_download_url")).toString();
        if (!dt::allowedReleaseAsset(QUrl(u),release.value(QStringLiteral("tag_name")).toString(),n,customReleaseSource())) continue;
        const QString lower = n.toLower();
        bool pick = false;
#if defined(Q_OS_WIN)
        pick = lower.contains(QLatin1String("win64")) && lower.endsWith(QLatin1String("setup.exe"));
#else
        if (!appImagePath().isEmpty())
            pick = lower.contains(QLatin1String("linux")) && lower.endsWith(QLatin1String(".appimage"));
        else if (isSystemInstall())
            pick = lower.contains(QLatin1String("linux")) && lower.endsWith(QLatin1String(".deb"));
        else
            pick = lower.contains(QLatin1String("linux")) && lower.endsWith(QLatin1String(".tar.gz"));
#endif
        if (pick) {
            *name = n;
            *url = u;
            return true;
        }
    }
    if (error) *error = I18n::t(QStringLiteral("В релизе нет подходящего файла обновления."));
    return false;
}

QString UpdateManager::platformAssetSuffix() const
{
#if defined(Q_OS_WIN)
    return QStringLiteral("setup.exe");
#else
    if (!appImagePath().isEmpty()) return QStringLiteral(".AppImage");
    return isSystemInstall() ? QStringLiteral(".deb") : QStringLiteral(".tar.gz");
#endif
}

bool UpdateManager::isSystemInstall() const
{
#if defined(Q_OS_WIN)
    return true;
#else
    const QString exe = QFileInfo(QCoreApplication::applicationFilePath()).canonicalFilePath();
    return exe.startsWith(QLatin1String("/usr/")) || exe.startsWith(QLatin1String("/opt/"));
#endif
}

void UpdateManager::beginDownload()
{
    if (m_checksumsUrl.isEmpty()) {
        setState(Phase::Error, QString(), I18n::t(QStringLiteral("В релизе нет контрольных сумм (SHA256SUMS) — обновление отклонено.")));
        return;
    }
    if (!dt::allowedReleaseAsset(QUrl(m_checksumsUrl),m_latestTag,QStringLiteral("SHA256SUMS"),customReleaseSource())) {
        setState(Phase::Error, QString(), I18n::t(QStringLiteral("Некорректный ответ сервера обновлений.")));
        return;
    }
    QNetworkRequest req{ QUrl(m_checksumsUrl) };
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  QStringLiteral("DeepTiz-Browser/%1").arg(QCoreApplication::applicationVersion()));
    req.setTransferTimeout(30000);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::UserVerifiedRedirectPolicy);
    setState(Phase::Downloading, I18n::t(QStringLiteral("Обновление %1 скачивается…")).arg(m_latestVersion));
    QNetworkReply* reply = m_nam->get(req);
    protectUpdateReply(reply,m_latestTag,QStringLiteral("SHA256SUMS")); boundUpdateReply(reply,1024*1024);
    m_reply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply]() { onChecksumsReply(reply); });
}

void UpdateManager::onChecksumsReply(QNetworkReply* reply)
{
    if (!reply) return;
    const QNetworkReply::NetworkError netError = reply->error();
    const QString netErrorText = reply->errorString();
    const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const qint64 contentLength = reply->header(QNetworkRequest::ContentLengthHeader).toLongLong();
    if (contentLength > 1024 * 1024 || reply->bytesAvailable() > 1024 * 1024) {
        if (m_reply == reply) m_reply = nullptr;
        reply->deleteLater();
        setState(Phase::Error, QString(), I18n::t(QStringLiteral("Некорректный ответ сервера обновлений.")));
        return;
    }
    const QByteArray data = reply->readAll();
    if (m_reply == reply) m_reply = nullptr;
    reply->deleteLater();
    if (netError != QNetworkReply::NoError) {
        setState(Phase::Error, QString(),
                 I18n::t(QStringLiteral("Не удалось скачать контрольные суммы: %1")).arg(netErrorText));
        return;
    }
    if (httpStatus != 0 && (httpStatus < 200 || httpStatus >= 300)) {
        setState(Phase::Error, QString(),
                 I18n::t(QStringLiteral("Не удалось скачать контрольные суммы: HTTP %1")).arg(httpStatus));
        return;
    }
    m_expectedSha=dt::releaseDigest(data,m_assetName);
    if (m_expectedSha.isEmpty()) {
        setState(Phase::Error, QString(), I18n::t(QStringLiteral("В SHA256SUMS нет суммы для файла обновления.")));
        return;
    }
    resetDownload();
    const QString safeName = QFileInfo(m_assetName).fileName();
    const QString randName = QString::number(QRandomGenerator::global()->generate64(), 16)
                          + QString::number(QRandomGenerator::global()->generate64(), 16);
    m_downloadPath = QDir(QDir::tempPath()).filePath(QStringLiteral("deeptiz-update-") + randName
                                                     + QLatin1Char('-') + safeName);
    m_downloadFile = new QFile(m_downloadPath, this);
    if (!m_downloadFile->open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
        const QString err = I18n::t(QStringLiteral("Не удалось создать временный файл обновления."));
        delete m_downloadFile;
        m_downloadFile = nullptr;
        QFile::remove(m_downloadPath);
        setState(Phase::Error, QString(), err);
        return;
    }
    m_downloadFile->setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    m_downloadData.clear();
    m_received = 0;
    m_total = 0;
    m_downloading = true;
    if (!dt::allowedReleaseAsset(QUrl(m_assetUrl),m_latestTag,m_assetName,customReleaseSource())) {
        setState(Phase::Error, QString(), I18n::t(QStringLiteral("Некорректный ответ сервера обновлений.")));
        return;
    }
    QNetworkRequest req{ QUrl(m_assetUrl) };
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  QStringLiteral("DeepTiz-Browser/%1").arg(QCoreApplication::applicationVersion()));
    req.setTransferTimeout(120000);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::UserVerifiedRedirectPolicy);
    QNetworkReply* download = m_nam->get(req);
    protectUpdateReply(download,m_latestTag,m_assetName);
    download->setReadBufferSize(256*1024);
    m_reply = download;
    connect(download, &QNetworkReply::readyRead, this, [this, download]() {
        if (!m_downloadFile) return;
        const QByteArray chunk = download->readAll();
        if (m_downloadFile->size() + chunk.size() > kMaxUpdateBytes) {
            download->abort();
            return;
        }
        if (m_downloadFile->write(chunk)!=chunk.size()) download->abort();
    });
    connect(download, &QNetworkReply::downloadProgress, this, &UpdateManager::onAssetProgress);
    connect(download, &QNetworkReply::finished, this, [this, download]() { onAssetReply(download); });
}

void UpdateManager::onAssetProgress(qint64 received, qint64 total)
{
    m_received = received;
    m_total = total;
    if (m_phase == Phase::Downloading) emit statusChanged(state());
}

void UpdateManager::onAssetReply(QNetworkReply* reply)
{
    if (!reply) return;
    bool fileOk=true;
    if (m_downloadFile) {
        while (reply->bytesAvailable() > 0) {
            const QByteArray chunk = reply->readAll();
            if (m_downloadFile->size()+chunk.size()>kMaxUpdateBytes || m_downloadFile->write(chunk)!=chunk.size()) fileOk=false;
        }
        if (!m_downloadFile->flush()) fileOk=false;
        m_downloadFile->close();
        delete m_downloadFile;
        m_downloadFile = nullptr;
    }
    const QNetworkReply::NetworkError netError = reply->error();
    const QString netErrorText = reply->errorString();
    const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (m_reply == reply) m_reply = nullptr;
    reply->deleteLater();
    m_downloading = false;
    if (!fileOk) { QFile::remove(m_downloadPath); setState(Phase::Error,QString(),I18n::t(QStringLiteral("Файл обновления не сохранился."))); return; }
    if (netError != QNetworkReply::NoError) {
        if (!m_downloadPath.isEmpty())
            QFile::remove(m_downloadPath);
        setState(Phase::Error, QString(),
                 I18n::t(QStringLiteral("Не удалось скачать обновление: %1")).arg(netErrorText));
        return;
    }
    if (httpStatus != 0 && (httpStatus < 200 || httpStatus >= 300)) {
        QFile::remove(m_downloadPath);
        setState(Phase::Error, QString(),
                 I18n::t(QStringLiteral("Не удалось скачать обновление: HTTP %1")).arg(httpStatus));
        return;
    }
    finishDownload();
}

void UpdateManager::finishDownload()
{
    QFile f(m_downloadPath);
    if (!f.exists() || !f.open(QIODevice::ReadOnly)) {
        setState(Phase::Error, QString(), I18n::t(QStringLiteral("Файл обновления не сохранился.")));
        return;
    }
    if (f.size() <= 0 || f.size() > kMaxUpdateBytes) {
        f.close();
        QFile::remove(m_downloadPath);
        setState(Phase::Error, QString(), I18n::t(QStringLiteral("Файл обновления повреждён.")));
        return;
    }
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!hash.addData(&f)) {
        f.close();
        QFile::remove(m_downloadPath);
        setState(Phase::Error, QString(), I18n::t(QStringLiteral("Не удалось проверить обновление.")));
        return;
    }
    f.close();
    const QString actual = QString::fromLatin1(hash.result().toHex());
    if (actual.compare(m_expectedSha, Qt::CaseInsensitive) != 0) {
        QFile::remove(m_downloadPath);
        setState(Phase::Error, QString(), I18n::t(QStringLiteral("Контрольная сумма обновления не совпадает.")));
        return;
    }
#if defined(Q_OS_WIN)
    if (checkAuthenticode(m_downloadPath) == AuthenticodeState::Invalid) {
        QFile::remove(m_downloadPath);
        setState(Phase::Error, QString(),
                 I18n::t(QStringLiteral("Цифровая подпись установщика недействительна — установка отменена.")));
        return;
    }
#endif
    m_received = f.size();
    m_total = m_total > 0 ? m_total : m_received;
    setState(Phase::Ready, I18n::t(QStringLiteral("Обновление %1 загружено")).arg(m_latestVersion));
    maybePromptInstall();
}

void UpdateManager::maybePromptInstall()
{
    if (m_readyPrompted) return;
    m_readyPrompted = true;
    if (qEnvironmentVariableIsSet("DEEPTIZ_NO_UPDATE_PROMPT")) return;
    if (!QCoreApplication::instance()) return;
    if (QMessageBox::question(nullptr, I18n::t(QStringLiteral("Обновление DeepTiz")),
                              I18n::t(QStringLiteral("Доступно обновление DeepTiz %1. Установить сейчас?"))
                                  .arg(m_latestVersion),
                              QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes) == QMessageBox::Yes) {
        installUpdate();
    }
}

QVariantMap UpdateManager::installUpdate()
{
    QVariantMap out;
    if (m_phase != Phase::Ready || m_downloadPath.isEmpty() || !QFileInfo::exists(m_downloadPath)) {
        out[QStringLiteral("ok")] = false;
        out[QStringLiteral("error")] = I18n::t(QStringLiteral("Обновление ещё не готово к установке."));
        return out;
    }
    const QString exePath = QCoreApplication::applicationFilePath();
    const QStringList runArgs = QCoreApplication::arguments().mid(1);
    bool started = false;
    QString error;
#if defined(Q_OS_WIN)
    started = QProcess::startDetached(m_downloadPath,
                                      { QStringLiteral("/VERYSILENT"), QStringLiteral("/SUPPRESSMSGBOXES"),
                                        QStringLiteral("/NORESTART"), QStringLiteral("/CLOSEAPPLICATIONS") });
    if (!started) error = I18n::t(QStringLiteral("Не удалось запустить установщик обновления."));
#else
    if (!appImagePath().isEmpty() && m_assetName.toLower().endsWith(QLatin1String(".appimage"))) {
        started = applyAppImageUpdate(m_downloadPath, &error);
        if (started) {
            QStringList args = runArgs;
            QProcess::startDetached(appImagePath(), args);
        }
    } else if (isSystemInstall() && m_assetName.toLower().endsWith(QLatin1String(".deb"))) {
        const QString script = QStringLiteral("pkexec dpkg -i %1; nohup %2 >/dev/null 2>&1 &")
                                   .arg(shellQuote(m_downloadPath), shellQuote(exePath));
        started = QProcess::startDetached(QStringLiteral("/bin/sh"), { QStringLiteral("-c"), script });
        if (!started) error = I18n::t(QStringLiteral("Не удалось запустить установку пакета обновления."));
    } else if (m_assetName.toLower().endsWith(QLatin1String(".tar.gz"))) {
        started = applyPortableLinuxUpdate(m_downloadPath, &error);
        if (started) {
            QStringList args = runArgs;
            QProcess::startDetached(exePath, args);
        }
    } else {
        error = I18n::t(QStringLiteral("Этот тип обновления нельзя установить автоматически."));
    }
#endif
    if (!started) {
        setState(Phase::Error, QString(), error.isEmpty() ? I18n::t(QStringLiteral("Не удалось установить обновление.")) : error);
        out[QStringLiteral("ok")] = false;
        out[QStringLiteral("error")] = m_error;
        return out;
    }
    out[QStringLiteral("ok")] = true;
    out[QStringLiteral("restarting")] = true;
    m_phase = Phase::Idle;
    QTimer::singleShot(120, qApp, &QCoreApplication::quit);
    return out;
}

void UpdateManager::resetDownload()
{
    if (m_downloadFile) {
        m_downloadFile->close();
        delete m_downloadFile;
        m_downloadFile = nullptr;
    }
    m_downloadData.clear();
    m_received = 0;
    m_total = 0;
    m_readyPrompted = false;
}
