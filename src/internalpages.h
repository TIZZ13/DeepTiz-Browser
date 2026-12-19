#pragma once

#include <QHash>
#include <QWebEngineUrlSchemeHandler>

class InternalSchemeHandler : public QWebEngineUrlSchemeHandler
{
public:
    explicit InternalSchemeHandler(QObject* parent = nullptr);

    void requestStarted(QWebEngineUrlRequestJob* job) override;

private:
    QByteArray asset(const QString& path, QByteArray* mime) const;
    QByteArray page(const QString& host) const;

    QByteArray m_qwebchannel;
    mutable QHash<QString, QByteArray> m_pages;
};
