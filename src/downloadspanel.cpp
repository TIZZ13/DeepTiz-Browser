#include "downloadspanel.h"
#include "icons.h"
#include "theme.h"
#include "util.h"
#include "widgets.h"

#include <QApplication>
#include <QFileInfo>
#include <QFontMetrics>
#include <QFrame>
#include <QGraphicsOpacityEffect>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QProgressBar>
#include <QPropertyAnimation>
#include <QScreen>
#include <QScrollArea>
#include <QToolButton>
#include <QUrl>
#include <algorithm>
#include <QVBoxLayout>
#include "i18n.h"

namespace {

struct FileBadgeInfo {
    QString label;
    QString fg;
    QString bg;
    QString border;
};

FileBadgeInfo badgeForFile(const QString& fileName)
{
    QString ext = QFileInfo(fileName).suffix().toLower();
    if (ext.isEmpty()) return { QStringLiteral("FILE"), QStringLiteral("#c9ced8"), QStringLiteral("rgba(255,255,255,0.07)"), QStringLiteral("rgba(255,255,255,0.10)") };
    if (ext == QLatin1String("jpeg")) ext = QStringLiteral("jpg");
    const QString label = ext.left(4).toUpper();
    auto pack = [](const QString& fg, const QColor& base) {
        return FileBadgeInfo{ QString(), fg,
            QStringLiteral("rgba(%1,%2,%3,0.16)").arg(base.red()).arg(base.green()).arg(base.blue()),
            QStringLiteral("rgba(%1,%2,%3,0.30)").arg(base.red()).arg(base.green()).arg(base.blue()) };
    };
    static const QStringList archives = { "zip", "rar", "7z", "tar", "gz", "bz2", "xz", "iso" };
    static const QStringList images = { "png", "jpg", "webp", "gif", "svg", "bmp", "ico", "avif" };
    static const QStringList videos = { "mp4", "mkv", "mov", "webm", "avi", "m4v", "ts" };
    static const QStringList audio = { "mp3", "flac", "wav", "ogg", "m4a", "opus", "aac" };
    static const QStringList docs = { "pdf", "doc", "docx", "xls", "xlsx", "ppt", "pptx", "txt", "md", "rtf", "csv" };
    static const QStringList code = { "js", "ts", "py", "rs", "go", "c", "cpp", "h", "hpp", "java", "json", "html", "css", "sh" };
    static const QStringList exec = { "exe", "msi", "bat", "cmd", "scr", "ps1", "vbs", "msix", "dll" };
    FileBadgeInfo b;
    if (archives.contains(ext)) b = pack(QStringLiteral("#d8b47e"), QColor(190, 150, 90));
    else if (images.contains(ext)) b = pack(QStringLiteral("#8fc6a8"), QColor(95, 165, 125));
    else if (videos.contains(ext)) b = pack(QStringLiteral("#c7a4dc"), QColor(150, 110, 180));
    else if (audio.contains(ext)) b = pack(QStringLiteral("#9fb4e0"), QColor(110, 135, 190));
    else if (docs.contains(ext)) b = pack(QStringLiteral("#a9c1e8"), QColor(105, 140, 195));
    else if (code.contains(ext)) b = pack(QStringLiteral("#e0c08a"), QColor(190, 155, 95));
    else if (exec.contains(ext)) b = pack(QStringLiteral("#e0a0a0"), QColor(180, 95, 95));
    else b = pack(QStringLiteral("#c9ced8"), QColor(160, 170, 185));
    b.label = label;
    return b;
}

QString hostOf(const QString& url)
{
    const QUrl u(url);
    if (!u.isValid() || u.host().isEmpty()) return url;
    return u.host();
}

} // namespace

DownloadsPanel::DownloadsPanel(Theme* theme, DownloadManager* manager, QWidget* parent)
    : QWidget(parent)
    , m_theme(theme)
    , m_manager(manager)
{
    setAttribute(Qt::WA_TranslucentBackground, true);
    setFocusPolicy(Qt::NoFocus);
    setFixedWidth(436);
    hide();

    const ThemeColors c = theme ? theme->colors() : ThemeColors{};
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    m_panel = new QFrame(this);
    m_panel->setObjectName(QStringLiteral("dtDlPanel"));
    m_panel->setStyleSheet(QStringLiteral(
        "QFrame#dtDlPanel { background: rgba(%1,%2,%3,247); border: 1px solid rgba(235,235,240,0.17); border-radius: 16px; }"
        "QFrame#dtDlSep { background: rgba(235,235,240,0.10); border: none; }")
        .arg(c.surfaceAlt.red()).arg(c.surfaceAlt.green()).arg(c.surfaceAlt.blue()));
    outer->addWidget(m_panel);

    auto* root = new QVBoxLayout(m_panel);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // Заголовок
    auto* header = new QWidget(m_panel);
    header->setAttribute(Qt::WA_TranslucentBackground, true);
    auto* hl = new QHBoxLayout(header);
    hl->setContentsMargins(18, 12, 10, 10);
    hl->setSpacing(8);
    auto* title = new QLabel(I18n::t(QStringLiteral("Загрузки")), header);
    QFont tf = title->font();
    tf.setPixelSize(15);
    tf.setWeight(QFont::DemiBold);
    title->setFont(tf);
    title->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(c.text.name()));
    m_countPill = new QLabel(header);
    m_countPill->setFont(QFont(title->font().family(), -1, QFont::Medium));
    m_countPill->setStyleSheet(QStringLiteral(
        "color: %1; background: rgba(255,255,255,0.07); border-radius: 8px; padding: 2px 8px; font-size: 11px;")
        .arg(c.muted.name()));
    m_countPill->hide();
    auto* folderBtn = new IconButton(QStringLiteral("folder"), c.muted, c.text,
                                     I18n::t(QStringLiteral("Открыть папку загрузок")), 16, header);
    folderBtn->setButtonSize(28, 28);
    folderBtn->setFocusPolicy(Qt::NoFocus);
    auto* clearBtn = new IconButton(QStringLiteral("trash"), c.muted, c.text,
                                    I18n::t(QStringLiteral("Очистить завершённые")), 15, header);
    clearBtn->setButtonSize(28, 28);
    clearBtn->setFocusPolicy(Qt::NoFocus);
    hl->addWidget(title);
    hl->addWidget(m_countPill);
    hl->addStretch(1);
    hl->addWidget(folderBtn);
    hl->addWidget(clearBtn);
    root->addWidget(header);

    auto* sep1 = new QFrame(m_panel);
    sep1->setObjectName(QStringLiteral("dtDlSep"));
    sep1->setFixedHeight(1);
    root->addWidget(sep1);

    // Список
    m_scroll = new QScrollArea(m_panel);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setWidgetResizable(true);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_scroll->setFocusPolicy(Qt::NoFocus);
    m_scroll->setStyleSheet(QStringLiteral(
        "QScrollArea { background: transparent; border: none; }"
        "QScrollArea > QWidget > QWidget { background: transparent; }"));
    m_scroll->viewport()->setStyleSheet(QStringLiteral("background: transparent;"));
    m_listInner = new QWidget(m_scroll);
    m_listInner->setAttribute(Qt::WA_TranslucentBackground, true);
    m_listLayout = new QVBoxLayout(m_listInner);
    m_listLayout->setContentsMargins(8, 8, 8, 8);
    m_listLayout->setSpacing(2);
    m_scroll->setWidget(m_listInner);
    root->addWidget(m_scroll, 1);

    // Пустое состояние
    m_empty = new QWidget(m_panel);
    m_empty->setAttribute(Qt::WA_TranslucentBackground, true);
    auto* el = new QVBoxLayout(m_empty);
    el->setContentsMargins(24, 26, 24, 26);
    el->setSpacing(8);
    auto* emptyIcon = new QLabel(m_empty);
    emptyIcon->setFixedSize(48, 48);
    emptyIcon->setAlignment(Qt::AlignCenter);
    emptyIcon->setPixmap(Icons::pixmap(QStringLiteral("download"), 24, c.muted));
    emptyIcon->setStyleSheet(QStringLiteral(
        "background: rgba(255,255,255,0.055); border: 1px solid rgba(235,235,240,0.10); border-radius: 24px;"));
    m_emptyTitle = new QLabel(I18n::t(QStringLiteral("Пока нет загрузок")), m_empty);
    m_emptyTitle->setAlignment(Qt::AlignCenter);
    QFont et = m_emptyTitle->font();
    et.setPixelSize(13);
    et.setWeight(QFont::Medium);
    m_emptyTitle->setFont(et);
    m_emptyTitle->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(c.text.name()));
    auto* emptySub = new QLabel(I18n::t(QStringLiteral("Скачанные файлы появятся здесь — с прогрессом, паузой и быстрым открытием.")), m_empty);
    emptySub->setAlignment(Qt::AlignCenter);
    emptySub->setWordWrap(true);
    emptySub->setStyleSheet(QStringLiteral("color: %1; background: transparent; font-size: 12px;").arg(c.muted.name()));
    el->addWidget(emptyIcon, 0, Qt::AlignHCenter);
    el->addWidget(m_emptyTitle);
    el->addWidget(emptySub);
    root->addWidget(m_empty);

    auto* sep2 = new QFrame(m_panel);
    sep2->setObjectName(QStringLiteral("dtDlSep"));
    sep2->setFixedHeight(1);
    root->addWidget(sep2);

    // Нижняя строка
    auto* footer = new QWidget(m_panel);
    footer->setAttribute(Qt::WA_TranslucentBackground, true);
    auto* fl = new QHBoxLayout(footer);
    fl->setContentsMargins(12, 8, 14, 10);
    fl->setSpacing(8);
    auto* allBtn = new QToolButton(footer);
    allBtn->setObjectName(QStringLiteral("dtDlAll"));
    allBtn->setText(I18n::t(QStringLiteral("Все загрузки")));
    allBtn->setCursor(Qt::PointingHandCursor);
    allBtn->setFocusPolicy(Qt::NoFocus);
    allBtn->setAutoRaise(true);
    allBtn->setStyleSheet(QStringLiteral(
        "QToolButton#dtDlAll { color: %1; background: transparent; border: none; font-size: 12.5px; font-weight: 500; padding: 5px 8px; border-radius: 8px; }"
        "QToolButton#dtDlAll:hover { color: %2; background: rgba(255,255,255,0.06); }")
        .arg(c.text.name(), c.accent.name()));
    auto* hint = new QLabel(QStringLiteral("Ctrl+J"), footer);
    hint->setStyleSheet(QStringLiteral("color: %1; background: transparent; font-size: 11px;").arg(c.muted.name()));
    fl->addWidget(allBtn);
    fl->addStretch(1);
    fl->addWidget(hint);
    root->addWidget(footer);

    connect(allBtn, &QToolButton::clicked, this, [this]() {
        hide();
        emit downloadsPageRequested();
    });
    connect(folderBtn, &QAbstractButton::clicked, this, [this]() {
        emit openDownloadsFolderRequested();
    });
    connect(clearBtn, &QAbstractButton::clicked, this, [this]() {
        if (m_manager) m_manager->clearFinished();
    });

    m_refreshTimer = new QTimer(this);
    m_refreshTimer->setSingleShot(true);
    m_refreshTimer->setInterval(80);
    connect(m_refreshTimer, &QTimer::timeout, this, [this]() {
        if (isVisible()) rebuild();
    });

    if (m_manager) {
        connect(m_manager, &DownloadManager::changed, this, [this]() { scheduleRefresh(); });
        connect(m_manager, &DownloadManager::downloadStarted, this, [this](quint32) { scheduleRefresh(); });
    }
    rebuild();
}

void DownloadsPanel::scheduleRefresh()
{
    if (isVisible() && m_refreshTimer) m_refreshTimer->start();
}

bool DownloadsPanel::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::MouseButtonPress) {
        auto* me = static_cast<QMouseEvent*>(event);
        const QPoint g = me->globalPosition().toPoint();
        const bool inside = rect().contains(mapFromGlobal(g));
        QWidget* a = m_anchor.data();
        const bool onAnchor = a && a->isVisible() && a->rect().contains(a->mapFromGlobal(g));
        if (!inside && !onAnchor) {
            closeAnimated();
            return false;
        }
    } else if (event->type() == QEvent::KeyPress) {
        auto* ke = static_cast<QKeyEvent*>(event);
        if (ke->key() == Qt::Key_Escape && isVisible()) {
            closeAnimated();
            return true;
        }
    } else if (event->type() == QEvent::ApplicationDeactivate) {
        closeAnimated();
        return false;
    }
    if (watched == parentWidget() && isVisible() && !m_closing
        && (event->type() == QEvent::Resize || event->type() == QEvent::Move || event->type() == QEvent::LayoutRequest)) {
        placeNearAnchor();
    }
    return QWidget::eventFilter(watched, event);
}

void DownloadsPanel::hideEvent(QHideEvent* event)
{
    if (m_appFilter && qApp) {
        qApp->removeEventFilter(this);
        m_appFilter = false;
    }
    stopAnim();
    clearOpacityFx();
    m_closing = false;
    QWidget::hideEvent(event);
}

void DownloadsPanel::refresh()
{
    rebuild();
}

QWidget* DownloadsPanel::createRow(const DownloadItem& item)
{
    const ThemeColors c = m_theme ? m_theme->colors() : ThemeColors{};
    const bool requested = item.state == QWebEngineDownloadRequest::DownloadRequested;
    const bool inProgress = item.state == QWebEngineDownloadRequest::DownloadInProgress;
    const bool active = requested || inProgress;
    const bool completed = item.state == QWebEngineDownloadRequest::DownloadCompleted;
    const bool cancelled = item.state == QWebEngineDownloadRequest::DownloadCancelled;
    const qint64 total = item.total > 0 ? item.total : (completed ? item.received : 0);
    int pct = 0;
    if (item.total > 0) pct = static_cast<int>((item.received * 100) / item.total);
    else if (completed) pct = 100;
    pct = qBound(0, pct, 100);

    auto* row = new QFrame(m_listInner);
    row->setObjectName(QStringLiteral("dtDlRow"));
    row->setStyleSheet(QStringLiteral(
        "QFrame#dtDlRow { background: transparent; border-radius: 10px; }"
        "QFrame#dtDlRow:hover { background: rgba(255,255,255,0.045); }"));
    auto* rl = new QHBoxLayout(row);
    rl->setContentsMargins(10, 9, 6, 9);
    rl->setSpacing(11);

    const FileBadgeInfo bi = badgeForFile(item.fileName);
    auto* badge = new QLabel(row);
    badge->setFixedSize(38, 38);
    badge->setAlignment(Qt::AlignCenter);
    QFont bf = badge->font();
    bf.setPixelSize(bi.label.length() >= 4 ? 8 : 9);
    bf.setWeight(QFont::DemiBold);
    badge->setFont(bf);
    badge->setText(bi.label);
    badge->setStyleSheet(QStringLiteral(
        "QLabel { color: %1; background: %2; border: 1px solid %3; border-radius: 10px; letter-spacing: 0.03em; }")
        .arg(bi.fg, bi.bg, bi.border));

    auto* body = new QVBoxLayout();
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(3);

    const QString displayName = item.fileName.isEmpty()
                                ? (item.url.isEmpty() ? I18n::t(QStringLiteral("Файл")) : QUrl(item.url).fileName())
                                : item.fileName;
    auto* name = new QLabel(row);
    QFont nf = name->font();
    nf.setPixelSize(13);
    nf.setWeight(QFont::Medium);
    name->setFont(nf);
    name->setText(QFontMetrics(nf).elidedText(displayName.isEmpty() ? I18n::t(QStringLiteral("Файл")) : displayName, Qt::ElideMiddle, 235));
    name->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(c.text.name()));
    QString tip = displayName;
    if (!item.path.isEmpty()) tip += QLatin1Char('\n') + item.path;
    if (!item.url.isEmpty()) tip += QLatin1Char('\n') + item.url;
    if (!item.scanSummary.isEmpty()) tip += QLatin1Char('\n') + item.scanSummary;
    if (!item.scanDetails.isEmpty()) tip += QLatin1Char('\n') + item.scanDetails;
    name->setToolTip(tip);

    QString status;
    QColor statusColor = c.muted;
    if (requested) {
        status = I18n::t(QStringLiteral("Подготовка…"));
    } else if (inProgress) {
        if (item.paused) {
            status = I18n::t(QStringLiteral("Приостановлено · %1%")).arg(pct);
        } else if (item.total > 0) {
            status = I18n::t(QStringLiteral("Скачивается · %1% · %2 из %3"))
                         .arg(pct).arg(dt::formatBytes(item.received), dt::formatBytes(item.total));
        } else {
            status = I18n::t(QStringLiteral("Скачивается · %1")).arg(dt::formatBytes(item.received));
        }
    } else if (completed) {
        status = I18n::t(QStringLiteral("Готово · %1")).arg(dt::formatBytes(total > 0 ? total : item.received));
        if (item.scanState == 1) status += I18n::t(QStringLiteral(" · проверка…"));
        else if (item.scanState == 2) { status += I18n::t(QStringLiteral(" · проверено")); }
        else if (item.scanState == 3) { status += I18n::t(QStringLiteral(" · подозрительный файл")); statusColor = c.text; }
        else if (item.scanState == 4) { status += I18n::t(QStringLiteral(" · опасно")); statusColor = c.danger; }
    } else if (cancelled) {
        status = I18n::t(QStringLiteral("Отменено"));
    } else {
        status = item.reason.isEmpty() ? I18n::t(QStringLiteral("Прервано")) : I18n::t(QStringLiteral("Прервано · %1")).arg(item.reason);
        statusColor = c.danger;
    }
    auto* statusLbl = new QLabel(row);
    QFont sf = statusLbl->font();
    sf.setPixelSize(11);
    statusLbl->setFont(sf);
    statusLbl->setText(QFontMetrics(sf).elidedText(status, Qt::ElideRight, 250));
    statusLbl->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(statusColor.name()));
    statusLbl->setToolTip(item.url.isEmpty() ? item.path : hostOf(item.url));

    body->addWidget(name);
    body->addWidget(statusLbl);

    if (active) {
        auto* bar = new QProgressBar(row);
        bar->setRange(0, 100);
        bar->setValue(pct);
        bar->setTextVisible(false);
        bar->setFixedHeight(5);
        bar->setFocusPolicy(Qt::NoFocus);
        QColor chunk = c.accent;
        if (item.paused) chunk = c.muted;
        bar->setStyleSheet(QStringLiteral(
            "QProgressBar { background: rgba(255,255,255,0.09); border: none; border-radius: 2px; }"
            "QProgressBar::chunk { background: rgb(%1,%2,%3); border-radius: 2px; }")
            .arg(chunk.red()).arg(chunk.green()).arg(chunk.blue()));
        body->addSpacing(3);
        body->addWidget(bar);
    }

    auto* actions = new QHBoxLayout();
    actions->setContentsMargins(0, 0, 0, 0);
    actions->setSpacing(1);
    auto makeBtn = [&](const QString& icon, const QString& tip, bool danger = false) {
        auto* b = new IconButton(icon, c.muted, danger ? c.danger : c.text, tip, 15, row);
        b->setButtonSize(27, 27);
        b->setFocusPolicy(Qt::NoFocus);
        b->setDangerHover(danger);
        actions->addWidget(b);
        return b;
    };
    const quint32 id = item.id;
    if (inProgress) {
        auto* pause = makeBtn(item.paused ? QStringLiteral("play") : QStringLiteral("pause"),
                              item.paused ? I18n::t(QStringLiteral("Продолжить загрузку")) : I18n::t(QStringLiteral("Приостановить загрузку")));
        connect(pause, &QAbstractButton::clicked, this, [this, id, paused = item.paused]() {
            if (!m_manager) return;
            if (paused) m_manager->resumeDownload(id);
            else m_manager->pauseDownload(id);
        });
        auto* cancel = makeBtn(QStringLiteral("x"), I18n::t(QStringLiteral("Отменить загрузку")), true);
        connect(cancel, &QAbstractButton::clicked, this, [this, id]() {
            if (m_manager) m_manager->cancelDownload(id);
        });
    } else if (requested) {
        auto* cancel = makeBtn(QStringLiteral("x"), I18n::t(QStringLiteral("Отменить загрузку")), true);
        connect(cancel, &QAbstractButton::clicked, this, [this, id]() {
            if (m_manager) m_manager->cancelDownload(id);
        });
    } else if (completed) {
        if (m_manager && m_manager->canOpen(item)) {
            auto* open = makeBtn(QStringLiteral("external"), I18n::t(QStringLiteral("Открыть файл")));
            connect(open, &QAbstractButton::clicked, this, [this, id]() {
                if (m_manager) m_manager->openDownload(id);
            });
        }
        auto* remove = makeBtn(QStringLiteral("x"), I18n::t(QStringLiteral("Убрать из списка")), true);
        connect(remove, &QAbstractButton::clicked, this, [this, id]() {
            if (m_manager) m_manager->removeItem(id);
        });
    } else {
        auto* remove = makeBtn(QStringLiteral("x"), I18n::t(QStringLiteral("Убрать из списка")), true);
        connect(remove, &QAbstractButton::clicked, this, [this, id]() {
            if (m_manager) m_manager->removeItem(id);
        });
    }

    rl->addWidget(badge, 0, Qt::AlignTop);
    rl->addLayout(body, 1);
    rl->addLayout(actions);
    return row;
}

void DownloadsPanel::rebuild()
{
    if (!m_listLayout) return;
    while (QLayoutItem* it = m_listLayout->takeAt(0)) {
        if (QWidget* w = it->widget()) {
            w->hide();
            w->deleteLater();
        }
        delete it;
    }
    const QList<DownloadItem>& items = m_manager ? m_manager->items() : QList<DownloadItem>();
    const bool empty = items.isEmpty();
    int activeCount = 0;
    for (const DownloadItem& d : items) {
        if (d.state == QWebEngineDownloadRequest::DownloadRequested
            || d.state == QWebEngineDownloadRequest::DownloadInProgress) ++activeCount;
    }
    if (empty) {
        m_scroll->hide();
        m_empty->show();
        m_countPill->hide();
        m_listLayout->addStretch(1);
        m_emptyTitle->setText(I18n::t(QStringLiteral("Пока нет загрузок")));
        m_empty->setMinimumHeight(190);
        setFixedHeight(54 + 1 + 190 + 1 + 44);
        return;
    }
    m_scroll->show();
    m_empty->hide();
    if (activeCount > 0) {
        m_countPill->setText(I18n::t(QStringLiteral("%1 активн%2")).arg(activeCount)
                                 .arg(activeCount == 1 ? I18n::t(QStringLiteral("а")) : I18n::t(QStringLiteral("ы"))));
        m_countPill->show();
    } else {
        m_countPill->hide();
    }

    // Сначала активные, затем остальные — новые выше.
    QList<DownloadItem> activeItems, doneItems;
    for (const DownloadItem& d : items) {
        if (d.state == QWebEngineDownloadRequest::DownloadRequested
            || d.state == QWebEngineDownloadRequest::DownloadInProgress) activeItems.append(d);
        else doneItems.append(d);
    }
    std::reverse(activeItems.begin(), activeItems.end());
    std::reverse(doneItems.begin(), doneItems.end());
    for (const DownloadItem& d : activeItems) m_listLayout->addWidget(createRow(d));
    for (const DownloadItem& d : doneItems) m_listLayout->addWidget(createRow(d));
    m_listLayout->addStretch(1);
    m_listLayout->activate();
    m_listInner->adjustSize();

    int contentH = m_listInner->sizeHint().height();
    if (contentH <= 0) contentH = m_listLayout->sizeHint().height();
    const int scrollH = qBound(86, contentH + 4, 410);
    m_scroll->setFixedHeight(scrollH);
    setFixedHeight(54 + 1 + scrollH + 1 + 44);
    update();
}

QPoint DownloadsPanel::targetPos() const
{
    QWidget* host = parentWidget();
    if (!host) return QPoint(0, 0);
    QWidget* anchor = m_anchor.data();
    QPoint p;
    if (anchor && anchor->window() == host->window()) {
        p = anchor->mapTo(host, QPoint(anchor->width(), anchor->height() + 6));
        p.rx() -= width();
    } else {
        p = QPoint(host->width() - width() - 10, 54);
    }
    const int x = qBound(8, p.x(), qMax(8, host->width() - width() - 8));
    int y = qMax(8, p.y());
    if (y + height() > host->height() - 8) y = qMax(8, host->height() - height() - 8);
    return QPoint(x, y);
}

void DownloadsPanel::stopAnim()
{
    if (m_posAnim) m_posAnim->stop();
    if (m_opacityAnim) m_opacityAnim->stop();
    m_posAnim = nullptr;
    m_opacityAnim = nullptr;
}

void DownloadsPanel::clearOpacityFx()
{
    if (!m_opacityFx) return;
    m_opacityFx = nullptr;
    if (m_panel) m_panel->setGraphicsEffect(nullptr); // QWidget сам удаляет прошлый эффект
}

void DownloadsPanel::placeNearAnchor()
{
    if (!parentWidget()) return;
    if (m_posAnim && m_posAnim->state() == QAbstractAnimation::Running) return;
    move(targetPos());
}

void DownloadsPanel::popupAt(QWidget* anchor)
{
    m_anchor = anchor;
    stopAnim();
    clearOpacityFx();
    m_closing = false;
    rebuild();
    const QPoint target = targetPos();
    const bool anim = m_theme && m_theme->animations();
    if (!anim) {
        move(target);
        show();
        raise();
    } else {
        const QPoint offset(0, -7);
        m_opacityFx = new QGraphicsOpacityEffect(m_panel);
        m_opacityFx->setOpacity(0.0);
        m_panel->setGraphicsEffect(m_opacityFx);
        move(target + offset);
        show();
        raise();
        auto* posAnim = new QPropertyAnimation(this, "pos", this);
        posAnim->setDuration(230);
        posAnim->setStartValue(target + offset);
        posAnim->setEndValue(target);
        posAnim->setEasingCurve(QEasingCurve::OutCubic);
        m_posAnim = posAnim;
        posAnim->start(QAbstractAnimation::DeleteWhenStopped);
        auto* opAnim = new QPropertyAnimation(m_opacityFx, "opacity", this);
        opAnim->setDuration(210);
        opAnim->setStartValue(0.0);
        opAnim->setEndValue(1.0);
        opAnim->setEasingCurve(QEasingCurve::OutCubic);
        m_opacityAnim = opAnim;
        connect(opAnim, &QPropertyAnimation::finished, this, [this, opAnim]() {
            if (m_opacityAnim == opAnim) m_opacityAnim = nullptr;
            if (!m_closing) clearOpacityFx();
        });
        opAnim->start(QAbstractAnimation::DeleteWhenStopped);
    }
    if (!m_appFilter && qApp) {
        qApp->installEventFilter(this);
        m_appFilter = true;
    }
}

void DownloadsPanel::closeAnimated()
{
    if (!isVisible() || m_closing) return;
    m_closing = true;
    stopAnim();
    const bool anim = m_theme && m_theme->animations();
    if (!anim) {
        clearOpacityFx();
        hide();
        return;
    }
    if (!m_opacityFx) {
        m_opacityFx = new QGraphicsOpacityEffect(m_panel);
        m_opacityFx->setOpacity(1.0);
        m_panel->setGraphicsEffect(m_opacityFx);
    }
    const QPoint from = pos();
    const QPoint to = targetPos() + QPoint(0, -4);
    auto* posAnim = new QPropertyAnimation(this, "pos", this);
    posAnim->setDuration(165);
    posAnim->setStartValue(from);
    posAnim->setEndValue(to);
    posAnim->setEasingCurve(QEasingCurve::InOutCubic);
    m_posAnim = posAnim;
    posAnim->start(QAbstractAnimation::DeleteWhenStopped);

    auto* opAnim = new QPropertyAnimation(m_opacityFx, "opacity", this);
    opAnim->setDuration(165);
    opAnim->setStartValue(m_opacityFx->opacity());
    opAnim->setEndValue(0.0);
    opAnim->setEasingCurve(QEasingCurve::InOutCubic);
    m_opacityAnim = opAnim;
    connect(opAnim, &QPropertyAnimation::finished, this, [this, opAnim]() {
        if (m_opacityAnim == opAnim) m_opacityAnim = nullptr;
        if (m_closing) {
            clearOpacityFx();
            hide();
        }
    });
    opAnim->start(QAbstractAnimation::DeleteWhenStopped);
}
