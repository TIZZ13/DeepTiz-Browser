#include "downloadmanager.h"
#include "downloadpolicy.h"
#include "filescanner.h"
#include "settings.h"
#include "util.h"

#include <QApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QMessageBox>
#include <QPushButton>
#include <QStandardPaths>
#include <QUrl>
#include <QtConcurrent/QtConcurrentRun>
#include "i18n.h"

DownloadManager::DownloadManager(Settings* settings, QObject* parent)
    : QObject(parent), m_settings(settings)
{
}

DownloadItem DownloadManager::latest() const
{
    if (m_items.isEmpty()) return DownloadItem{};
    return m_items.last();
}

int DownloadManager::activeCount() const
{
    int n = 0;
    for (const DownloadItem& it : m_items) {
        if (it.state == QWebEngineDownloadRequest::DownloadRequested
            || it.state == QWebEngineDownloadRequest::DownloadInProgress)
            ++n;
    }
    return n;
}

int DownloadManager::indexOf(quint32 id) const
{
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items.at(i).id == id) return i;
    }
    return -1;
}

void DownloadManager::handleDownload(QWebEngineDownloadRequest* request)
{
    if (!request) return;

    QString dir = m_settings ? m_settings->str(QStringLiteral("downloadDir")).trimmed() : QString();
    if (dir.isEmpty()) {
        dir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
        if (dir.isEmpty()) dir = QDir::homePath() + QStringLiteral("/Downloads");
    }
    dir = QDir::cleanPath(dir);

    const bool ask = m_settings && m_settings->flag(QStringLiteral("askDownloadDir"));
    if (ask) {
        const QString chosen = QFileDialog::getExistingDirectory(nullptr, I18n::t(QStringLiteral("Выберите папку для загрузки")), dir,
                                                                 QFileDialog::ShowDirsOnly | QFileDialog::DontUseNativeDialog);
        if (chosen.isEmpty()) {
            request->cancel();
            return;
        }
        dir = chosen;
    }
    if (!QDir().mkpath(dir)) {
        request->cancel();
        return;
    }

    QString suggested = request->suggestedFileName();
    if (suggested.isEmpty()) {
        suggested = QFileInfo(request->url().path()).fileName();
    }
    if (suggested.isEmpty()) suggested = QStringLiteral("download");
    const QString unique = dt::uniquePath(dir, suggested);
    const QString finalName = QFileInfo(unique).fileName();

    request->setDownloadDirectory(dir);
    request->setDownloadFileName(finalName);

    DownloadItem item;
    item.id = m_nextId++;
    item.request = request;
    item.url = request->url().toString();
    item.fileName = finalName;
    item.path = QDir(dir).filePath(finalName);
    item.mime = request->mimeType();
    item.received = request->receivedBytes();
    item.total = request->totalBytes();
    item.state = request->state();
    item.paused = request->isPaused();
    m_items.append(item);

    connect(request, &QWebEngineDownloadRequest::stateChanged, this, [this, request]() {
        refreshItem(request);
    });
    connect(request, &QWebEngineDownloadRequest::receivedBytesChanged, this, [this, request]() {
        refreshItem(request);
    });
    connect(request, &QWebEngineDownloadRequest::totalBytesChanged, this, [this, request]() {
        refreshItem(request);
    });
    connect(request, &QObject::destroyed, this, [this, request]() {
        for (DownloadItem& it : m_items) {
            if (it.request.data() == request) it.request = nullptr;
        }
        emit changed();
    });

    request->accept();
    const quint32 id = item.id;
    emit downloadStarted(id);
    emit changed();
}

void DownloadManager::refreshItem(QWebEngineDownloadRequest* req)
{
    if (!req) return;
    for (DownloadItem& it : m_items) {
        if (it.request.data() == req) {
            it.received = req->receivedBytes();
            it.total = req->totalBytes();
            it.state = static_cast<int>(req->state());
            it.paused = req->isPaused();
            it.reason = req->interruptReasonString();
            if (it.state == QWebEngineDownloadRequest::DownloadCompleted) {
                it.path = QDir(req->downloadDirectory()).filePath(req->downloadFileName());
                it.fileName = req->downloadFileName();
                if (it.total <= 0) it.total = it.received;
                if (it.scanState == 0 && m_settings && m_settings->flag(QStringLiteral("safeBrowsing"))) {
                    emit changed();
                    startScan(it.id);
                    return;
                }
            }
            emit changed();
            return;
        }
    }
}

void DownloadManager::startScan(quint32 id)
{
    const int i = indexOf(id);
    if (i < 0) return;
    DownloadItem& it = m_items[i];
    if (it.state != QWebEngineDownloadRequest::DownloadCompleted) return;
    if (it.scanState == 1) return;
    if (!m_settings || !m_settings->flag(QStringLiteral("safeBrowsing"))) {
        it.scanState = 0;
        it.scanSummary.clear();
        it.scanDetails.clear();
        emit changed();
        return;
    }
    const quint64 generation = ++it.scanGeneration;
    it.scanState = 1;
    it.scanSummary = I18n::t(QStringLiteral("Проверка файла…"));
    it.scanDetails.clear();
    const QString path = it.path;
    const QString fileName = it.fileName;
    const QString mime = it.mime;

    auto* watcher = new QFutureWatcher<FileScan::Result>(this);
    connect(watcher, &QFutureWatcher<FileScan::Result>::finished, this, [this, watcher, id, generation]() {
        const FileScan::Result res = watcher->result();
        watcher->deleteLater();
        const int idx = indexOf(id);
        if (idx < 0) return;
        DownloadItem& item = m_items[idx];
        if (item.state != QWebEngineDownloadRequest::DownloadCompleted || item.scanGeneration != generation) return;
        if (!m_settings || !m_settings->flag(QStringLiteral("safeBrowsing"))) {
            item.scanState = 0;
            item.scanSummary.clear();
            item.scanDetails.clear();
        } else {
            item.scanState = res.level == FileScan::Dangerous ? 4
                           : (res.level == FileScan::Suspicious ? 3 : 2);
            item.scanSummary = res.summary;
            item.scanDetails = res.details.join(QStringLiteral("\n"));
        }
        emit changed();
    });
    watcher->setFuture(QtConcurrent::run([path, fileName, mime]() {
        return FileScan::scanFile(path, fileName, mime);
    }));
    emit changed();
}

void DownloadManager::rescanCompleted()
{
    const bool enabled = m_settings && m_settings->flag(QStringLiteral("safeBrowsing"));
    for (DownloadItem& it : m_items) {
        if (it.state != QWebEngineDownloadRequest::DownloadCompleted) continue;
        ++it.scanGeneration;
        if (!enabled) {
            it.scanState = 0;
            it.scanSummary.clear();
            it.scanDetails.clear();
            continue;
        }
        it.scanState = 0;
        it.scanSummary.clear();
        it.scanDetails.clear();
    }
    emit changed();
    if (!enabled) return;
    const QList<quint32> ids = [this]() {
        QList<quint32> out;
        for (const DownloadItem& it : m_items) {
            if (it.state == QWebEngineDownloadRequest::DownloadCompleted) out << it.id;
        }
        return out;
    }();
    for (quint32 id : ids) startScan(id);
}

void DownloadManager::pauseDownload(quint32 id)
{
    const int i = indexOf(id);
    if (i < 0) return;
    if (auto* r = m_items.at(i).request.data()) {
        if (r->state() == QWebEngineDownloadRequest::DownloadInProgress) r->pause();
    }
}

void DownloadManager::resumeDownload(quint32 id)
{
    const int i = indexOf(id);
    if (i < 0) return;
    if (auto* r = m_items.at(i).request.data()) {
        if (r->state() == QWebEngineDownloadRequest::DownloadInProgress && r->isPaused()) r->resume();
    }
}

void DownloadManager::cancelDownload(quint32 id)
{
    const int i = indexOf(id);
    if (i < 0) return;
    if (auto* r = m_items.at(i).request.data()) r->cancel();
}

bool DownloadManager::canOpen(const DownloadItem& item) const
{
    return item.state == QWebEngineDownloadRequest::DownloadCompleted
        && dt::hasOpenableScanVerdict(m_settings && m_settings->flag(QStringLiteral("safeBrowsing")), item.scanState)
        && QFileInfo(item.path).isFile();
}

void DownloadManager::openDownload(quint32 id)
{
    const int i = indexOf(id);
    if (i < 0) return;
    const DownloadItem it = m_items.at(i); // A modal confirmation can re-enter and change the list.
    if (it.state == QWebEngineDownloadRequest::DownloadCompleted && QFileInfo::exists(it.path)) {
        if (!canOpen(it)) return;
        if (m_settings && m_settings->flag(QStringLiteral("safeBrowsing"))
            && (it.scanState == 3 || it.scanState == 4)) {
            const bool danger = it.scanState == 4;
            QMessageBox box(QApplication::activeWindow());
            box.setIcon(danger ? QMessageBox::Critical : QMessageBox::Warning);
            box.setWindowTitle(danger ? I18n::t(QStringLiteral("Опасный файл")) : I18n::t(QStringLiteral("Подозрительный файл")));
            box.setText(I18n::t(QStringLiteral("Проверка файлов DeepTiz: %1")).arg(
                danger ? I18n::t(QStringLiteral("файл выглядит опасным")) : I18n::t(QStringLiteral("файл может быть опасным"))));
            QString info = I18n::t(QStringLiteral("Файл: %1")).arg(it.fileName);
            if (!it.scanSummary.isEmpty()) info += QLatin1Char('\n') + it.scanSummary;
            if (!it.scanDetails.isEmpty()) info += QLatin1Char('\n') + it.scanDetails;
            info += I18n::t(QStringLiteral("\n\nОткрыть его всё равно?"));
            box.setInformativeText(info);
            QPushButton* openBtn = box.addButton(I18n::t(QStringLiteral("Открыть всё равно")), QMessageBox::AcceptRole);
            QPushButton* cancelBtn = box.addButton(I18n::t(QStringLiteral("Отмена")), QMessageBox::RejectRole);
            box.setDefaultButton(cancelBtn);
            box.setEscapeButton(cancelBtn);
            box.exec();
            if (box.clickedButton() != openBtn) return;
        }
        const int current = indexOf(id);
        if (current < 0 || m_items.at(current).scanGeneration != it.scanGeneration || !canOpen(m_items.at(current))) return;
        QDesktopServices::openUrl(QUrl::fromLocalFile(it.path));
    } else {
        openDownloadsFolder();
    }
}

void DownloadManager::openDownloadsFolder()
{
    QString dir = m_settings ? m_settings->str(QStringLiteral("downloadDir")).trimmed() : QString();
    if (dir.isEmpty()) dir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    if (dir.isEmpty()) dir = QDir::homePath() + QStringLiteral("/Downloads");
    QDir().mkpath(dir);
    QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
}

void DownloadManager::removeItem(quint32 id)
{
    const int i = indexOf(id);
    if (i < 0) return;
    const int st = m_items.at(i).state;
    if (st == QWebEngineDownloadRequest::DownloadRequested
        || st == QWebEngineDownloadRequest::DownloadInProgress) return;
    m_items.removeAt(i);
    emit changed();
}

void DownloadManager::clearFinished()
{
    bool removed = false;
    for (int i = m_items.size() - 1; i >= 0; --i) {
        const int st = m_items.at(i).state;
        if (st == QWebEngineDownloadRequest::DownloadCompleted
            || st == QWebEngineDownloadRequest::DownloadCancelled
            || st == QWebEngineDownloadRequest::DownloadInterrupted) {
            m_items.removeAt(i);
            removed = true;
        }
    }
    if (removed) emit changed();
}
