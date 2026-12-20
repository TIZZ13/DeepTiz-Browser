#pragma once

#include <QHash>
#include <QWebEngineUrlSchemeHandler>

class ExtensionManager;

class InternalSchemeHandler : public QWebEngineUrlSchemeHandler
{
public:
    explicit InternalSchemeHandler(ExtensionManager* extensions = nullptr, QObject* parent = nullptr);

    void requestStarted(QWebEngineUrlRequestJob* job) override;

private:
    QByteArray asset(const QString& path, QByteArray* mime) const;
    QByteArray page(const QString& host) const;

    ExtensionManager* m_extensions = nullptr;
    QByteArray m_qwebchannel;
    mutable QHash<QString, QByteArray> m_pages;
};
