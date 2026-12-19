#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include "i18n.h"

class AdBlocker;
class Settings;
class QNetworkAccessManager;
class QNetworkReply;

class FilterUpdater : public QObject
{
    Q_OBJECT
public:
    FilterUpdater(AdBlocker* blocker, Settings* settings, QObject* parent = nullptr);

    void maybeAutoUpdate();
    void updateNow();
    bool isBusy() const { return m_busy; }
    QString statusText() const { return m_status; }
    qint64 lastSuccessMs() const { return m_lastSuccess; }

    static QStringList listNames();
    static QString listUrl(const QString& name);

signals:
    void statusChanged();

private:
    void finishJob(QNetworkReply* reply, const QString& name, const QString& url);

    AdBlocker* m_blocker = nullptr;
    Settings* m_settings = nullptr;
    QNetworkAccessManager* m_nam = nullptr;
    bool m_busy = false;
    int m_pending = 0;
    int m_succeeded = 0;
    QString m_status = I18n::t(QStringLiteral("Списки готовы к работе"));
    qint64 m_lastSuccess = 0;
};
