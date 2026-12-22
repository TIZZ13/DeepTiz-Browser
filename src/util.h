#pragma once

#include <QString>
#include <QUrl>
#include <QVariantMap>

namespace dt {

QString configDir();
QString defaultChromeUa(const QString& chromeFullVersion = QStringLiteral("140.0.0.0"));
QString dataDir();
QString filtersDir();
QString prettyUrl(const QUrl& url, bool showFull = false);
QString prettyUrl(const QString& urlString, bool showFull = false);
qint64 totalMemoryMb();
qint64 availableMemoryMb();
// 3: <= 2.5 GB, 2: <= 4 GB, 1: <= 8 GB, 0: larger or unknown.
int memoryTier(qint64 totalMb);
QUrl stripTrackingParams(const QUrl& url, bool* changed = nullptr);
bool hasTrackingParams(const QUrl& url);
QString baseDomain(const QString& host);
bool isLocalHost(const QString& host);
bool isIpHost(const QString& host);
// Локальная страница: file://, deeptiz://, localhost / 127.x / ::1
bool isLocalPageOrigin(const QUrl& origin);
bool sameSite(const QUrl& a, const QUrl& b);
QString formatBytes(qint64 bytes);
QString nowIso();
QString hostOf(const QUrl& url);
bool isWebUrl(const QUrl& url);
bool isCaptchaOrChallengeUrl(const QUrl& url);
QString sanitizeFileName(const QString& name);
QString uniquePath(const QString& dir, const QString& fileName);

} // namespace dt
