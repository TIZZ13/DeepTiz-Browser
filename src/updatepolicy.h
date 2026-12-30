#pragma once
#include <QUrl>
#include <QRegularExpression>
#include <QStringList>

namespace dt {
inline bool secureUpdateUrl(const QUrl& url)
{
    return url.isValid() && url.userInfo().isEmpty() && !url.host().isEmpty()
        && url.scheme()==QLatin1String("https") && url.port(443)==443 && !url.hasFragment();
}
inline bool customUpdateOrigin(const QUrl& url, const QUrl& custom)
{
    if (custom.isEmpty() || !url.isValid() || !url.userInfo().isEmpty() || url.hasFragment()) return false;
    const bool safe=secureUpdateUrl(url) || (url.scheme()==QLatin1String("http")
        && (url.host()==QLatin1String("127.0.0.1") || url.host()==QLatin1String("localhost") || url.host()==QLatin1String("::1")));
    return safe && url.scheme()==custom.scheme() && url.host()==custom.host()
        && url.port(url.scheme()==QLatin1String("https")?443:80)==custom.port(custom.scheme()==QLatin1String("https")?443:80);
}
inline bool updateTag(const QString& tag)
{
    static const QRegularExpression re(QStringLiteral("^[vV]?[0-9]{1,4}\\.[0-9]{1,3}\\.[0-9]{1,3}$"));
    return re.match(tag).hasMatch();
}
inline bool updateAssetName(const QString& name)
{
    static const QRegularExpression re(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9._+-]{0,180}$"));
    return re.match(name).hasMatch() && name!=QLatin1String(".") && name!=QLatin1String("..");
}
inline bool allowedReleaseMetadata(const QUrl& url,const QUrl& custom={})
{
    if (!custom.isEmpty()) return customUpdateOrigin(url,custom);
    return secureUpdateUrl(url) && url.host()==QLatin1String("api.github.com") &&
        url.path().compare(QStringLiteral("/repos/TIZZ13/DeepTiz-Browser/releases/latest"),Qt::CaseInsensitive)==0 && !url.hasQuery();
}
inline bool allowedReleaseAsset(const QUrl& url,const QString& tag,const QString& name,const QUrl& custom={})
{
    if (!updateAssetName(name) || !updateTag(tag)) return false;
    if (!custom.isEmpty()) return customUpdateOrigin(url,custom);
    if (!secureUpdateUrl(url) || url.host()!=QLatin1String("github.com") || url.hasQuery()) return false;
    const QString prefix=QStringLiteral("/TIZZ13/DeepTiz-Browser/releases/download/");
    const QString path=url.path();
    return path.startsWith(prefix,Qt::CaseInsensitive) && path.mid(prefix.size())==tag+QLatin1Char('/')+name;
}
inline bool allowedReleaseRedirect(const QUrl& url,const QString& tag,const QString& name,const QUrl& custom={})
{
    if (!custom.isEmpty()) return customUpdateOrigin(url,custom);
    if (allowedReleaseAsset(url,tag,name)) return true;
    if (!secureUpdateUrl(url)) return false;
    return url.host()==QLatin1String("release-assets.githubusercontent.com")
        || url.host()==QLatin1String("objects.githubusercontent.com")
        || url.host()==QLatin1String("github-releases.githubusercontent.com");
}
inline QString releaseDigest(const QByteArray& data,const QString& name)
{
    if (!updateAssetName(name)) return {};
    QString result;
    static const QRegularExpression hashRe(QStringLiteral("^[0-9a-f]{64}$"));
    for (const QByteArray& raw:data.split('\n')) {
        const auto parts=QString::fromLatin1(raw).trimmed().split(QRegularExpression(QStringLiteral("\\s+")),Qt::SkipEmptyParts);
        if (parts.size()!=2) continue;
        QString file=parts.last(); if (file.startsWith(QLatin1Char('*'))) file.remove(0,1);
        if (file!=name) continue;
        const QString hash=parts.first().toLower();
        if (!hashRe.match(hash).hasMatch() || !result.isEmpty()) return {};
        result=hash;
    }
    return result;
}
}
