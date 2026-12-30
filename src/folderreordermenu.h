#pragma once

#include <QAction>
#include <QApplication>
#include <QHideEvent>
#include <QKeyEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QStyleOptionMenuItem>
#include <QVariantAnimation>
#include <functional>
#include <utility>

// Reorder only stored siblings in this popup. Until a drag crosses the
// platform threshold this is still a native menu (keyboard, clicks, submenus).
class FolderReorderMenu final : public QMenu
{
public:
    using Commit = std::function<bool(const QString&, const QString&)>;
    FolderReorderMenu(QWidget *parent, bool animate, Commit commit)
        : QMenu(parent), m_animate(animate), m_commit(std::move(commit))
    {
        setAttribute(Qt::WA_TranslucentBackground);
    }

protected:
    void mousePressEvent(QMouseEvent *e) override
    {
        if (m_settling) reset();
        QAction *a = actionAt(e->position().toPoint());
        if (e->button() == Qt::LeftButton && a && a->isEnabled()
            && !a->isSeparator() && !a->data().toString().isEmpty()) {
            m_press = a;
            m_start = e->position().toPoint();
            // Cancel hover-opening a child while deciding click vs drag.
            setActiveAction(nullptr);
            e->accept();
            return;
        }
        QMenu::mousePressEvent(e);
    }

    void mouseMoveEvent(QMouseEvent *e) override
    {
        if (!m_press || !(e->buttons() & Qt::LeftButton)) {
            QMenu::mouseMoveEvent(e);
            return;
        }
        const QPoint pos = e->position().toPoint();
        if (m_rows.isEmpty() && (pos - m_start).manhattanLength() >= QApplication::startDragDistance())
            beginDrag();
        if (!m_rows.isEmpty()) preview(pos);
        e->accept();
    }

    void mouseReleaseEvent(QMouseEvent *e) override
    {
        // A visible child popup grabs the pointer. Qt forwards moves and
        // presses over the parent, but not every release (notably on XWayland).
        // Complete the original gesture in its owning menu's coordinates.
        if (!m_press && e->button() == Qt::LeftButton) {
            for (QWidget *w = parentWidget(); w; w = w->parentWidget()) {
                auto *owner = dynamic_cast<FolderReorderMenu*>(w);
                if (!owner) break;
                if (!owner->m_press && !owner->m_eatRelease) continue;
                const auto local = owner->mapFromGlobal(e->globalPosition());
                QMouseEvent release(e->type(), local, e->globalPosition(), e->button(),
                                    e->buttons(), e->modifiers(), e->pointingDevice());
                owner->mouseReleaseEvent(&release);
                e->accept();
                return;
            }
        }
        if (m_eatRelease && e->button() == Qt::LeftButton) {
            m_eatRelease = false; e->accept(); return;
        }
        if (!m_press || e->button() != Qt::LeftButton) { QMenu::mouseReleaseEvent(e); return; }
        const QPoint pos = e->position().toPoint();
        if (m_rows.isEmpty()) {
            QAction *a = std::exchange(m_press, nullptr);
            if (actionAt(pos) == a) {
                QMouseEvent down(QEvent::MouseButtonPress, m_start, mapToGlobal(m_start),
                                 Qt::LeftButton, Qt::LeftButton, e->modifiers(), e->pointingDevice());
                QMenu::mousePressEvent(&down);
                QMenu::mouseReleaseEvent(e);
            } else e->accept();
            return;
        }
        preview(pos);
        const bool validDrop = m_band.contains(pos);
        if (!validDrop) m_order = originalOrder();
        QAction *item = m_press;
        if (validDrop && m_order != originalOrder()) {
            const int next = m_order.indexOf(m_source) + 1;
            const auto all = actions();
            // This successor can be a footer command, a separator, or the
            // first stored item of the next native menu column.
            QAction *before = next < m_order.size() ? m_rows[m_order[next]].action
                : all.value(all.indexOf(m_rows.last().action) + 1, nullptr);
            const QString anchor = before ? before->data().toString() : QString();
            if (m_commit(item->data().toString(), anchor)) {
                removeAction(item);
                insertAction(before, item);
            } else m_order = originalOrder();
        }
        m_rows[m_source].y = m_dragY;
        m_press = nullptr;
        m_settling = true;
        unsetCursor();
        retarget();
        e->accept();
    }

    void keyPressEvent(QKeyEvent *e) override
    {
        if (m_press && e->key() == Qt::Key_Escape) {
            reset(); m_eatRelease = true; e->accept(); return;
        }
        if (m_press) { e->accept(); return; }
        QMenu::keyPressEvent(e);
    }
    void hideEvent(QHideEvent *e) override
    {
        reset();
        QMenu::hideEvent(e);
    }
    void paintEvent(QPaintEvent *e) override
    {
        QMenu::paintEvent(e);
        if (m_rows.isEmpty() || (!m_press && !m_settling)) return;
        QPainter p(this);
        p.setClipRect(m_band);
        QStyleOption pane;
        pane.initFrom(this);
        pane.rect = rect();
        style()->drawPrimitive(QStyle::PE_PanelMenu, &pane, &p, this);
        auto draw = [&](int i) {
            const Row &r = m_rows[i];
            QStyleOptionMenuItem opt;
            initStyleOption(&opt, r.action);
            opt.rect = r.box;
            opt.rect.moveTop(qRound(i == m_source && m_press ? m_dragY : r.y));
            opt.state.setFlag(QStyle::State_Selected, i == m_source);
            // The moving row must occlude neighbours while crossing them.
            if (i == m_source) {
                p.save(); p.setClipRect(opt.rect, Qt::IntersectClip);
                style()->drawPrimitive(QStyle::PE_PanelMenu, &pane, &p, this);
                p.restore();
            }
            style()->drawControl(QStyle::CE_MenuItem, &opt, &p, this);
        };
        for (int i = 0; i < m_rows.size(); ++i) if (i != m_source) draw(i);
        draw(m_source);
    }
private:
    struct Row { QAction *action; QRect box; qreal y, from, to; };
    QList<int> originalOrder() const {
        QList<int> out; out.reserve(m_rows.size());
        for (int i = 0; i < m_rows.size(); ++i) out.append(i);
        return out;
    }
    void beginDrag() {
        // The finger/mouse is sorting the folder row, not navigating into it.
        for (auto *a : actions()) if (auto *sub = a->menu(); sub && sub->isVisible()) sub->hide();
        const QRect src = actionGeometry(m_press);
        for (QAction *a : actions()) {
            const QRect box = actionGeometry(a);
            if (a->data().toString().isEmpty() || !box.isValid() || box.x()!=src.x()) continue;
            const qreal y = box.top();
            if (a == m_press) m_source = m_rows.size();
            m_rows.append({a, box, y, y, y});
            m_band = m_band.united(box);
        }
        if (m_source < 0) { reset(); return; }
        m_order = originalOrder(); m_dragY = src.top(); m_grabY = m_start.y() - src.top();
        setCursor(Qt::ClosedHandCursor);
    }
    void preview(QPoint pos) {
        const QRect src = m_rows[m_source].box;
        m_dragY = qBound(m_band.top(), pos.y() - m_grabY, m_band.bottom() - src.height() + 1);
        // Find the closest legal top position in the packed sibling list.
        // Include both extremes; comparing only with stationary centres makes
        // the first slot unreachable when the lifted row is clamped at the top.
        auto order = originalOrder();
        order.removeAll(m_source);
        int slot = 0, top = m_band.top();
        while (slot < order.size()) {
            const int height = m_rows[order[slot]].box.height();
            if (m_dragY < top + height * .5) break;
            top += height; ++slot;
        }
        order.insert(slot, m_source);
        if (order != m_order) { m_order = order; retarget(); }
        update(m_band);
    }
    void retarget() {
        if (m_motion) m_motion->stop();
        int y = m_band.top();
        for (int i : std::as_const(m_order)) {
            Row &r = m_rows[i]; r.from = r.y; r.to = y;
            y += r.box.height();
            if (!m_animate) r.y = r.to;
        }
        if (m_animate) {
            if (!m_motion) {
                // A large bookmark tree may contain many menus, but only
                // the one actually being sorted needs an animation object.
                m_motion = new QVariantAnimation(this);
                m_motion->setStartValue(0.);
                m_motion->setEndValue(1.);
                m_motion->setEasingCurve(QEasingCurve::OutCubic);
                connect(m_motion, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
                    for (Row &r : m_rows) r.y = r.from + (r.to - r.from) * v.toReal();
                    update(m_band);
                });
                connect(m_motion, &QVariantAnimation::finished, this, [this] {
                    if (m_settling) reset();
                });
            }
            m_motion->setDuration(m_settling ? 145 : 190);
            m_motion->start();
        } else if (m_settling) reset();
        update(m_band);
    }
    void reset() {
        if (m_motion) m_motion->stop();
        m_rows.clear(); m_order.clear(); m_press = nullptr;
        m_source = -1; m_settling = false; m_eatRelease = false;
        m_band = {}; unsetCursor(); update();
    }
    bool m_animate, m_settling = false, m_eatRelease = false;
    Commit m_commit;
    QVariantAnimation *m_motion = nullptr;
    QAction *m_press = nullptr;
    QList<Row> m_rows;
    QList<int> m_order;
    QRect m_band;
    QPoint m_start;
    int m_source = -1, m_grabY = 0;
    qreal m_dragY = 0;
};
