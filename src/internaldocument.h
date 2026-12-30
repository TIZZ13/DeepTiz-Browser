#pragma once
#include <QByteArray>
#include <QStringList>
#include <QUrl>

namespace dt {
inline const QStringList& internalPageHosts()
{
    static const QStringList hosts = {
        QStringLiteral("newtab"), QStringLiteral("settings"), QStringLiteral("history"),
        QStringLiteral("bookmarks"), QStringLiteral("downloads"), QStringLiteral("error"),
        QStringLiteral("welcome"), QStringLiteral("setup")
    };
    return hosts;
}
inline bool isPrivilegedDocument(const QUrl& u)
{
    if (!u.isValid() || u.scheme() != QLatin1String("deeptiz") || !u.userInfo().isEmpty()
        || u.port(-1) != -1 || !internalPageHosts().contains(u.host())) return false;
    const auto path = u.path();
    return path.isEmpty() || path == QLatin1String("/") || path == QLatin1String("/index.html");
}
inline bool mayReadBuiltInResource(const QUrl& initiator)
{
    // Empty initiator is a native browser navigation. Nonempty initiators
    // must be one of our own UI origins, not a website or an extension.
    return initiator.isEmpty() || (initiator.isValid() && initiator.scheme() == QLatin1String("deeptiz")
        && initiator.userInfo().isEmpty() && initiator.port(443) == 443
        && internalPageHosts().contains(initiator.host()));
}
inline bool isOwnExtensionDocument(const QUrl& u, const QString& id)
{
    return !id.isEmpty() && u.isValid() && u.scheme() == QLatin1String("deeptiz")
        && u.host() == id && u.userInfo().isEmpty() && u.port(443) == 443;
}
// A valid JSON string is not automatically safe in an HTML script element.
// Escape markup delimiters while keeping the decoded JSON exactly unchanged.
inline QByteArray jsonForInlineScript(QByteArray json)
{
    return json.replace("<", "\\u003c").replace(">", "\\u003e").replace("&", "\\u0026")
               .replace("\xe2\x80\xa8", "\\u2028").replace("\xe2\x80\xa9", "\\u2029");
}
}
