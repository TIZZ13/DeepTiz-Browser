#pragma once

#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QWebEngineDownloadRequest>

class Settings;

struct DownloadItem {
    quint32 id = 0;
    QPointer<QWebEngineDownloadRequest> request;
    QString url;
    QString fileName;
    QString path;
    QString mime;
    qint64 received = 0;
    qint64 total = 0;
    int state = QWebEngineDownloadRequest::DownloadRequested;
    bool paused = false;
    QString reason;
    // 0 — проверка выключена, 1 — идёт, 2 — чисто, 3 — подозрительно, 4 — опасно
    int scanState = 0;
    quint64 scanGeneration = 0;
    QString scanSummary;
    QString scanDetails;
};

class DownloadManager : public QObject
{
    Q_OBJECT
public:
    explicit DownloadManager(Settings* settings, QObject* parent = nullptr);

    void handleDownload(QWebEngineDownloadRequest* request);
    const QList<DownloadItem>& items() const { return m_items; }
    DownloadItem latest() const;
    int activeCount() const;

    void pauseDownload(quint32 id);
    void resumeDownload(quint32 id);
    void cancelDownload(quint32 id);
    bool canOpen(const DownloadItem& item) const;
    void openDownload(quint32 id);
    void openDownloadsFolder();
    void clearFinished();
    void removeItem(quint32 id);
    void rescanCompleted();

signals:
    void changed();
    void downloadStarted(quint32 id);

private:
    void refreshItem(QWebEngineDownloadRequest* req);
    void startScan(quint32 id);
    int indexOf(quint32 id) const;

    Settings* m_settings = nullptr;
    QList<DownloadItem> m_items;
    quint32 m_nextId = 1;
};
