#pragma once

#include <QHash>
#include <functional>
#include <QWebEngineUrlSchemeHandler>

class ExtensionManager;

class InternalSchemeHandler : public QWebEngineUrlSchemeHandler
{
public:
    explicit InternalSchemeHandler(ExtensionManager* extensions = nullptr, QObject* parent = nullptr,
                                    std::function<QByteArray()> bootState = {});

    void requestStarted(QWebEngineUrlRequestJob* job) override;

private:
    QByteArray asset(const QString& path, QByteArray* mime) const;
    QByteArray page(const QString& host) const;

    ExtensionManager* m_extensions = nullptr;
    std::function<QByteArray()> m_bootState;
    QByteArray m_qwebchannel;
    mutable QHash<QString, QByteArray> m_pages;
    mutable QHash<QString, QByteArray> m_assetCache;
    mutable QHash<QString, QByteArray> m_assetCacheMimes;
    mutable qsizetype m_assetCacheBytes = 0;
};
