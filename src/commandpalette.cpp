#include "commandpalette.h"
#include "icons.h"
#include "theme.h"
#include "widgets.h"

#include <QApplication>
#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QPainterPath>
#include <QPropertyAnimation>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QVBoxLayout>
#include "i18n.h"

namespace {

QString kindLabel(const QString& kind)
{
    if (kind == QLatin1String("tab")) return I18n::t(QStringLiteral("Вкладка"));
    if (kind == QLatin1String("action")) return I18n::t(QStringLiteral("Действие"));
    if (kind == QLatin1String("bookmark")) return I18n::t(QStringLiteral("Закладка"));
    if (kind == QLatin1String("history")) return I18n::t(QStringLiteral("История"));
    if (kind == QLatin1String("open")) return I18n::t(QStringLiteral("Открыть"));
    if (kind == QLatin1String("search")) return I18n::t(QStringLiteral("Поиск"));
    return QString();
}

class PaletteDelegate : public QStyledItemDelegate
{
public:
    PaletteDelegate(Theme* theme, QObject* parent = nullptr)
        : QStyledItemDelegate(parent), m_theme(theme) {}

    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        Q_UNUSED(option);
        Q_UNUSED(index);
        return QSize(100, 50);
    }

    void paint(QPainter* p, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        if (!m_theme) return;
        const ThemeColors& c = m_theme->colors();
        const bool selected = option.state & QStyle::State_Selected;
        const bool hovered = option.state & QStyle::State_MouseOver;
        p->save();
        p->setRenderHint(QPainter::Antialiasing, true);
        const QRectF r = QRectF(option.rect).adjusted(8, 2, -8, -2);
        if (selected || hovered) {
            QColor bg = c.accent;
            bg.setAlpha(selected ? 58 : 26);
            QPainterPath path;
            path.addRoundedRect(r, 10, 10);
            p->fillPath(path, bg);
            if (selected) {
                p->setPen(QPen(QColor(c.accent.red(), c.accent.green(), c.accent.blue(), 120), 1.0));
                p->drawPath(path);
            }
        }
        const QIcon icon = index.data(Qt::DecorationRole).value<QIcon>();
        const QRectF iconRect(r.left() + 12, r.center().y() - 9, 18, 18);
        if (!icon.isNull()) {
            const QPixmap pm = icon.pixmap(QSize(18, 18));
            if (!pm.isNull()) p->drawPixmap(iconRect.toRect(), pm);
        }
        const QString title = index.data(Qt::DisplayRole).toString();
        const QString subtitle = index.data(Qt::UserRole + 1).toString();
        const QString kind = index.data(Qt::UserRole + 2).toString();
        const QString badge = kindLabel(kind);
        const qreal textLeft = iconRect.right() + 12;
        qreal textRight = r.right() - 12;
        QFont badgeFont = option.font;
        badgeFont.setPixelSize(10);
        badgeFont.setWeight(QFont::Medium);
        const QFontMetricsF bfm(badgeFont);
        const qreal badgeW = badge.isEmpty() ? 0 : bfm.horizontalAdvance(badge) + 16;
        if (!badge.isEmpty()) {
            const QRectF br(r.right() - 10 - badgeW, r.center().y() - 11, badgeW, 22);
            QPainterPath bp;
            bp.addRoundedRect(br, 8, 8);
            QColor bb(255, 255, 255, 15);
            p->fillPath(bp, bb);
            p->setFont(badgeFont);
            p->setPen(c.muted);
            p->drawText(br, Qt::AlignCenter, badge);
            textRight = br.left() - 10;
        }
        QFont tf = option.font;
        tf.setPixelSize(13);
        tf.setWeight(QFont::Medium);
        p->setFont(tf);
        p->setPen(selected ? c.text : QColor(c.text.red(), c.text.green(), c.text.blue(), 235));
        const QFontMetricsF tfm(tf);
        const QRectF titleRect(textLeft, r.top() + 6, qMax<qreal>(10, textRight - textLeft), 19);
        p->drawText(titleRect, Qt::AlignVCenter | Qt::AlignLeft,
                    tfm.elidedText(title, Qt::ElideRight, titleRect.width()));
        if (!subtitle.isEmpty()) {
            QFont sf = option.font;
            sf.setPixelSize(11);
            p->setFont(sf);
            p->setPen(c.muted);
            const QFontMetricsF sfm(sf);
            const QRectF subRect(textLeft, r.top() + 25, qMax<qreal>(10, textRight - textLeft), 16);
            p->drawText(subRect, Qt::AlignVCenter | Qt::AlignLeft,
                        sfm.elidedText(subtitle, Qt::ElideMiddle, subRect.width()));
        }
        p->restore();
    }

private:
    Theme* m_theme = nullptr;
};

} // namespace

CommandPalette::CommandPalette(Theme* theme, QWidget* parent)
    : QDialog(parent), m_theme(theme)
{
    setObjectName(QStringLiteral("dtCommandPalette"));
    setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setModal(true);
    setFixedSize(680, 468);

    const ThemeColors c = theme ? theme->colors() : ThemeColors{};
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    auto* panel = new QFrame(this);
    panel->setObjectName(QStringLiteral("dtPalettePanel"));
    panel->setStyleSheet(QStringLiteral(
        "QFrame#dtPalettePanel { background: rgba(%1,%2,%3,243); border: 1px solid rgba(235,235,240,0.16); border-radius: 16px; }"
        "QFrame#dtPaletteSep { background: rgba(235,235,240,0.10); border: none; max-height: 1px; }")
        .arg(c.surfaceAlt.red()).arg(c.surfaceAlt.green()).arg(c.surfaceAlt.blue()));
    outer->addWidget(panel);
    auto* lay = new QVBoxLayout(panel);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(0);

    auto* top = new QWidget(panel);
    top->setAttribute(Qt::WA_TranslucentBackground, true);
    auto* topLay = new QHBoxLayout(top);
    topLay->setContentsMargins(18, 12, 18, 12);
    topLay->setSpacing(12);
    auto* icon = new QLabel(top);
    icon->setFixedSize(20, 20);
    icon->setPixmap(Icons::pixmap(QStringLiteral("search"), 18, c.muted));
    icon->setStyleSheet(QStringLiteral("background: transparent;"));
    m_edit = new QLineEdit(top);
    m_edit->setObjectName(QStringLiteral("dtPaletteEdit"));
    m_edit->setPlaceholderText(I18n::t(QStringLiteral("Поиск по вкладкам, закладкам, истории и командам…")));
    m_edit->setFrame(false);
    QPalette pal = m_edit->palette();
    pal.setColor(QPalette::Text, c.text);
    pal.setColor(QPalette::PlaceholderText, c.muted);
    m_edit->setPalette(pal);
    m_edit->setStyleSheet(QStringLiteral(
        "QLineEdit#dtPaletteEdit { background: transparent; border: none; font-size: 16px; padding: 2px 0; }"));
    m_edit->installEventFilter(this);
    topLay->addWidget(icon);
    topLay->addWidget(m_edit, 1);
    auto* hint = new QLabel(QStringLiteral("Esc"), top);
    hint->setStyleSheet(QStringLiteral(
        "color: %1; background: rgba(255,255,255,0.06); border: 1px solid rgba(235,235,240,0.10);"
        " border-radius: 6px; padding: 2px 7px; font-size: 10px;").arg(c.muted.name()));
    topLay->addWidget(hint);
    lay->addWidget(top);

    auto* sep = new QFrame(panel);
    sep->setObjectName(QStringLiteral("dtPaletteSep"));
    sep->setFixedHeight(1);
    lay->addWidget(sep);

    m_list = new QListWidget(panel);
    m_list->setFrameShape(QFrame::NoFrame);
    m_list->setStyleSheet(QStringLiteral("QListWidget { background: transparent; border: none; outline: none; }"));
    m_list->setMouseTracking(true);
    m_list->setUniformItemSizes(true);
    m_list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    m_list->setFocusPolicy(Qt::NoFocus);
    m_list->setItemDelegate(new PaletteDelegate(theme, m_list));
    lay->addWidget(m_list, 1);

    m_empty = new QLabel(I18n::t(QStringLiteral("Ничего не найдено")), panel);
    m_empty->setAlignment(Qt::AlignCenter);
    m_empty->setStyleSheet(QStringLiteral("color: %1; background: transparent; font-size: 13px; padding: 24px;").arg(c.muted.name()));
    m_empty->hide();
    lay->addWidget(m_empty);

    auto* footer = new QWidget(panel);
    footer->setAttribute(Qt::WA_TranslucentBackground, true);
    auto* footLay = new QHBoxLayout(footer);
    footLay->setContentsMargins(18, 8, 18, 10);
    m_hint = new QLabel(I18n::t(QStringLiteral("↑↓ — выбор   ·   Enter — открыть   ·   Ctrl+K — палитра")), footer);
    m_hint->setStyleSheet(QStringLiteral("color: %1; background: transparent; font-size: 11px;").arg(c.muted.name()));
    footLay->addWidget(m_hint);
    footLay->addStretch(1);
    lay->addWidget(footer);

    connect(m_edit, &QLineEdit::textChanged, this, [this](const QString&) { refresh(); });
    connect(m_list, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) {
        if (item) chooseRow(m_list->row(item));
    });
    connect(m_list, &QListWidget::itemActivated, this, [this](QListWidgetItem* item) {
        if (item) chooseRow(m_list->row(item));
    });
}

void CommandPalette::setEntries(QList<PaletteEntry> entries)
{
    m_entries = std::move(entries);
    if (isVisible()) refresh();
}

void CommandPalette::setQueryHandler(std::function<QList<PaletteEntry>(const QString&)> handler)
{
    m_queryHandler = std::move(handler);
}

std::function<void()> CommandPalette::takeAction()
{
    auto a = std::move(m_action);
    m_action = nullptr;
    return a;
}

int CommandPalette::execAnimated(const QString& initialQuery)
{
    if (QWidget* p = parentWidget()) {
        const QPoint center = p->mapToGlobal(p->rect().center());
        move(center.x() - width() / 2, qMax(p->mapToGlobal(QPoint(0, 0)).y() + 74, center.y() - height() / 2 - 30));
    }
    m_edit->setText(initialQuery);
    m_edit->selectAll();
    refresh();
    setWindowOpacity(0.0);
    QPropertyAnimation* anim = new QPropertyAnimation(this, "windowOpacity", this);
    anim->setDuration(150);
    anim->setStartValue(0.0);
    anim->setEndValue(1.0);
    anim->setEasingCurve(QEasingCurve::OutCubic);
    QTimer::singleShot(0, this, [this]() { m_edit->setFocus(Qt::PopupFocusReason); });
    anim->start(QAbstractAnimation::DeleteWhenStopped);
    return exec();
}

void CommandPalette::showEvent(QShowEvent* event)
{
    QDialog::showEvent(event);
    m_edit->setFocus(Qt::PopupFocusReason);
}

void CommandPalette::refresh()
{
    const QString raw = m_edit->text().trimmed();
    auto norm = [](QString s) {
        s = s.toLower();
        s.replace(QChar(0x0451), QChar(0x0435)); // ё -> е
        return s;
    };
    const QString q = norm(raw);
    QList<PaletteEntry> matched;
    if (q.isEmpty()) {
        for (const PaletteEntry& e : std::as_const(m_entries)) {
            matched.append(e);
            if (matched.size() >= 60) break;
        }
    } else {
        struct Scored { PaletteEntry e; int score; int order; };
        QList<Scored> scored;
        const QStringList tokens = q.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        int order = 0;
        for (const PaletteEntry& e : std::as_const(m_entries)) {
            const QString title = norm(e.title);
            const QString sub = norm(e.subtitle);
            const QString extra = norm(e.searchText);
            const QString hay = title + QLatin1Char(' ') + sub + QLatin1Char(' ') + extra;
            bool all = true;
            for (const QString& t : tokens) {
                if (!hay.contains(t)) { all = false; break; }
            }
            if (!all) continue;
            int score = 0;
            if (title == q) score += 300;
            else if (title.startsWith(q)) score += 160;
            else if (title.contains(q)) score += 100;
            if (sub.contains(q)) score += 35;
            if (extra.contains(q)) score += 15;
            if (e.kind == QLatin1String("tab")) score += 25;
            if (e.kind == QLatin1String("action")) score += 10;
            scored.append({ e, score, order++ });
        }
        std::stable_sort(scored.begin(), scored.end(), [](const Scored& a, const Scored& b) {
            if (a.score != b.score) return a.score > b.score;
            return a.order < b.order;
        });
        for (const Scored& s : std::as_const(scored)) {
            matched.append(s.e);
            if (matched.size() >= 60) break;
        }
    }
    QList<PaletteEntry> extra;
    if (m_queryHandler && !raw.isEmpty()) {
        const QList<PaletteEntry> provided = m_queryHandler(raw);
        if (matched.isEmpty()) matched.append(provided);
        else extra = provided;
    }
    m_visible = matched + extra;
    if (m_visible.size() > 80) m_visible = m_visible.mid(0, 80);

    const ThemeColors c = m_theme ? m_theme->colors() : ThemeColors{};
    m_list->clear();
    for (const PaletteEntry& e : std::as_const(m_visible)) {
        auto* item = new QListWidgetItem;
        QIcon ic = e.icon;
        if (ic.isNull()) ic = Icons::icon(QStringLiteral("globe"), c.muted, c.text);
        item->setData(Qt::DecorationRole, ic);
        item->setData(Qt::DisplayRole, e.title);
        item->setData(Qt::UserRole + 1, e.subtitle);
        item->setData(Qt::UserRole + 2, e.kind);
        item->setSizeHint(QSize(100, 50));
        m_list->addItem(item);
    }
    const bool empty = m_visible.isEmpty();
    m_list->setVisible(!empty);
    m_empty->setVisible(empty);
    if (!empty) m_list->setCurrentRow(0);
}

void CommandPalette::chooseRow(int row)
{
    if (row < 0 || row >= m_visible.size()) return;
    m_action = m_visible.at(row).action;
    accept();
}

void CommandPalette::moveSelection(int delta)
{
    if (m_visible.isEmpty()) return;
    int row = m_list->currentRow();
    if (row < 0) row = 0;
    row = (row + delta) % m_visible.size();
    if (row < 0) row += m_visible.size();
    m_list->setCurrentRow(row);
    m_list->scrollToItem(m_list->item(row), QAbstractItemView::PositionAtCenter);
}

bool CommandPalette::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_edit) {
        if (event->type() == QEvent::KeyPress) {
            auto* ke = static_cast<QKeyEvent*>(event);
            if (ke->key() == Qt::Key_Down) { moveSelection(1); return true; }
            if (ke->key() == Qt::Key_Up) { moveSelection(-1); return true; }
            if (ke->key() == Qt::Key_PageDown) { moveSelection(6); return true; }
            if (ke->key() == Qt::Key_PageUp) { moveSelection(-6); return true; }
            if (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter) {
                chooseRow(m_list->currentRow());
                return true;
            }
            if (ke->key() == Qt::Key_Escape) {
                reject();
                return true;
            }
        } else if (event->type() == QEvent::FocusOut && isVisible()) {
            // Не закрываем при потере фокуса во время показа (например, оконным менеджером).
        }
    }
    return QDialog::eventFilter(watched, event);
}
