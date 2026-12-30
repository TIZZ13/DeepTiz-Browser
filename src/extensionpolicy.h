#pragma once
#include <QJsonObject>
#include <QJsonArray>
#include <QRegularExpression>
#include <QUrl>

namespace dt {
inline bool ordinaryWebPage(const QUrl& u)
{
    return u.isValid() && (u.scheme()==QLatin1String("http") || u.scheme()==QLatin1String("https"))
        && !u.host().isEmpty();
}
inline bool extensionHasPermission(const QJsonObject& manifest, const QString& permission)
{
    return manifest.value(QStringLiteral("permissions")).toArray().contains(permission);
}
inline bool extensionMatchesHost(const QString& pattern, const QUrl& u)
{
    if (!ordinaryWebPage(u)) return false;
    if (pattern == QLatin1String("<all_urls>")) return true;
    static const QRegularExpression re(QStringLiteral(R"(^(\*|https?)://([^/]+)/.*$)"));
    const auto m=re.match(pattern);
    if (!m.hasMatch() || (m.captured(1)!=QLatin1String("*") && m.captured(1)!=u.scheme())) return false;
    const auto host=m.captured(2).toLower();
    const auto actual=u.host().toLower();
    return host==QLatin1String("*") || host==actual
        || (host.startsWith(QLatin1String("*.")) &&
            (actual==host.mid(2) || actual.endsWith(host.mid(1))));
}
inline bool extensionHasHost(const QJsonObject& manifest, const QUrl& u)
{
    for (const QString& name : {QStringLiteral("permissions"),QStringLiteral("host_permissions")})
        for (const auto& perm:manifest.value(name).toArray())
            if (extensionMatchesHost(perm.toString(),u)) return true;
    return false;
}
inline bool extensionCanReadTab(const QJsonObject& manifest, const QUrl& u)
{
    return ordinaryWebPage(u) && (extensionHasPermission(manifest,QStringLiteral("tabs")) || extensionHasHost(manifest,u));
}
}
