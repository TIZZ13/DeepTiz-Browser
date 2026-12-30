#include "filterupdater.h"
#include "adblocker.h"
#include "settings.h"
#include "util.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include "filterstream.h"
#include <memory>
#include "i18n.h"

FilterUpdater::FilterUpdater(AdBlocker* blocker, Settings* settings, QObject* parent)
    : QObject(parent), m_blocker(blocker), m_settings(settings)
{
    m_nam = new QNetworkAccessManager(this);
}

QStringList FilterUpdater::listNames()
{
    return { QStringLiteral("easylist.txt"), QStringLiteral("easyprivacy.txt"),
             QStringLiteral("pgl.txt"), QStringLiteral("stevenblack.txt") };
}

QString FilterUpdater::listUrl(const QString& name)
{
    if (name == QLatin1String("easylist.txt")) return QStringLiteral("https://easylist.to/easylist/easylist.txt");
    if (name == QLatin1String("easyprivacy.txt")) return QStringLiteral("https://easylist.to/easylist/easyprivacy.txt");
    if (name == QLatin1String("pgl.txt")) return QStringLiteral("https://pgl.yoyo.org/adservers/serverlist.php?hostformat=hosts&showintro=0&mimetype=plaintext");
    if (name == QLatin1String("stevenblack.txt")) return QStringLiteral("https://raw.githubusercontent.com/StevenBlack/hosts/master/hosts");
    return QString();
}

void FilterUpdater::maybeAutoUpdate()
{
    if (m_busy || !m_settings || !m_settings->flag(QStringLiteral("filterLists"))) return;
    const QDir dir(dt::filtersDir());
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    bool need = false;
    for (const QString& name : listNames()) {
        const QFileInfo fi(dir.filePath(name));
        if (!fi.exists() || fi.size() < 1024) { need = true; break; }
        if (now - fi.lastModified().toMSecsSinceEpoch() > 5LL * 24 * 3600 * 1000) { need = true; break; }
    }
    if (need) updateNow();
}

void FilterUpdater::updateNow()
{
    if (m_busy) return;
    m_busy = true;
    m_succeeded = 0;
    m_pending = 0;
    m_status = I18n::t(QStringLiteral("Обновление списков…"));
    emit statusChanged();

    QDir().mkpath(dt::filtersDir());
    for (const QString& name : listNames()) {
        const QString url = listUrl(name);
        QNetworkRequest req{ QUrl(url) };
        req.setHeader(QNetworkRequest::UserAgentHeader, dt::defaultChromeUa(QStringLiteral("128.0.0.0")));
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        req.setTransferTimeout(30000);
        QNetworkReply* reply = m_nam->get(req);
        ++m_pending;
        auto sink = std::make_shared<dt::FilterStream>(QDir(dt::filtersDir()).filePath(name));
        reply->setReadBufferSize(dt::FilterStream::chunkSize);
        connect(reply, &QIODevice::readyRead, this, [reply, sink] {
            if (!sink->drain(*reply) && reply->isRunning()) reply->abort();
        });
        connect(reply, &QNetworkReply::finished, this, [this, reply, sink] {
            const bool ok = reply->error() == QNetworkReply::NoError && sink->drain(*reply);
            const bool saved = sink->finish(ok);
            reply->deleteLater();
            finishJob(saved);
        });
    }
}

void FilterUpdater::finishJob(bool saved)
{
    if (saved) {
        ++m_succeeded;
        m_lastSuccess = QDateTime::currentMSecsSinceEpoch();
    }
    --m_pending;
    if (m_pending <= 0) {
        m_pending = 0;
        m_busy = false;
        if (m_succeeded > 0) {
            m_status = I18n::t(QStringLiteral("Списки обновлены: %1 из %2")).arg(m_succeeded).arg(listNames().size());
        } else {
            m_status = I18n::t(QStringLiteral("Не удалось обновить списки — используются сохранённые"));
        }
        emit statusChanged();
        if (m_succeeded > 0 && m_blocker && (!m_settings || m_settings->flag(QStringLiteral("adblock")))) {
            m_blocker->reloadAsync(m_settings ? m_settings->str(QStringLiteral("customFilters")) : QString());
        }
    }
}
