#include "tabstrip.h"
#include "icons.h"
#include "theme.h"
#include "widgets.h"

#include <QApplication>
#include <QContextMenuEvent>
#include <QCursor>
#include <QEasingCurve>
#include <QEnterEvent>
#include <QFontMetrics>
#include <QMouseEvent>
#include <QPainter>
#include <QSet>
#include <QPainterPath>
#include <QPointer>
#include <QWindow>
#include "i18n.h"

namespace {

QColor mixColor(const QColor& a, const QColor& b, qreal t)
{
    t = qBound(0.0, t, 1.0);
    return QColor::fromRgbF(a.redF() * (1 - t) + b.redF() * t,
                            a.greenF() * (1 - t) + b.greenF() * t,
                            a.blueF() * (1 - t) + b.blueF() * t,
                            a.alphaF() * (1 - t) + b.alphaF() * t);
}

} // namespace

/* --------------------------------- TabItem --------------------------------- */

TabItem::TabItem(Theme* theme, QWidget* parent)
    : QWidget(parent), m_theme(theme)
{
    setAttribute(Qt::WA_Hover, true);
    setMouseTracking(true);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::NoFocus);

    m_spinTimer = new QTimer(this);
    m_spinTimer->setInterval(60);
    connect(m_spinTimer, &QTimer::timeout, this, [this]() {
        m_spin = (m_spin + 24) % 360;
        update();
    });

    m_hoverAnim = new QVariantAnimation(this);
    m_hoverAnim->setDuration(140);
    m_hoverAnim->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_hoverAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
        m_hoverT = v.toReal();
        update();
    });

    m_activeAnim = new QVariantAnimation(this);
    m_activeAnim->setDuration(140);
    m_activeAnim->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_activeAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
        m_activeT = v.toReal();
        update();
    });

    m_closeAnim = new QVariantAnimation(this);
    m_closeAnim->setDuration(120);
    m_closeAnim->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_closeAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
        m_closeT = v.toReal();
        update();
    });

    m_appearAnim = new QVariantAnimation(this);
    m_appearAnim->setDuration(210);
    m_appearAnim->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_appearAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
        m_appearT = qBound(0.0, v.toReal(), 1.0);
        update();
    });
}

void TabItem::playAppear()
{
    if (!m_theme || !m_theme->animations()) {
        m_appearT = 1.0;
        update();
        return;
    }
    m_appearAnim->stop();
    m_appearT = 0.0;
    m_appearAnim->setStartValue(0.0);
    m_appearAnim->setEndValue(1.0);
    m_appearAnim->start();
    update();
}

void TabItem::setDragVisual(bool dragging)
{
    if (m_dragVisual == dragging) return;
    m_dragVisual = dragging;
    update();
}

void TabItem::setVertical(bool vertical)
{
    if (m_vertical == vertical) return;
    m_vertical = vertical;
    update();
}

void TabItem::setTitle(const QString& title)
{
    const QString t = title.trimmed().isEmpty() ? I18n::t(QStringLiteral("Без названия")) : title.trimmed();
    if (m_title == t) return;
    m_title = t;
    setToolTip(t);
    update();
}

void TabItem::setIcon(const QIcon& icon)
{
    m_icon = icon;
    update();
}

void TabItem::setLoading(bool loading)
{
    if (m_loading == loading) return;
    m_loading = loading;
    if (m_loading) {
        if (m_theme && m_theme->animations()) m_spinTimer->start();
        else m_spinTimer->stop();
    } else {
        m_spinTimer->stop();
        m_spin = 0;
    }
    update();
}

void TabItem::animateTo(QVariantAnimation* anim, qreal target)
{
    qreal* member = nullptr;
    if (anim == m_hoverAnim) member = &m_hoverT;
    else if (anim == m_activeAnim) member = &m_activeT;
    else if (anim == m_closeAnim) member = &m_closeT;

    if (!m_theme || !m_theme->animations()) {
        anim->stop();
        if (member) *member = target;
        update();
        return;
    }
    anim->stop();
    anim->setStartValue(member ? *member : 0.0);
    anim->setEndValue(target);
    anim->start();
}

void TabItem::setActive(bool active)
{
    if (m_active == active) return;
    m_active = active;
    animateTo(m_activeAnim, active ? 1.0 : 0.0);
    update();
}

void TabItem::setSplit(bool split)
{
    if (m_split == split) return;
    m_split = split;
    update();
}

void TabItem::setPinned(bool pinned)
{
    if (m_pinned == pinned) return;
    m_pinned = pinned;
    update();
}

QRectF TabItem::closeRect() const
{
    if (m_vertical && width() < 104) {
        return QRectF(width() - 18.0, 3.0, 15.0, 15.0);
    }
    const qreal cy = height() / 2.0;
    return QRectF(width() - 26.0, cy - 9.0, 18.0, 18.0);
}

bool TabItem::closeVisible() const
{
    if (m_pinned) return false;
    if (m_vertical) return width() >= 26;
    return width() >= 76;
}

void TabItem::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);
    if (!m_theme) return;
    const ThemeColors& c = m_theme->colors();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    if (m_appearT < 0.999) {
        p.setOpacity(qBound(0.0, m_appearT, 1.0));
        p.translate((1.0 - m_appearT) * 10.0, 0.0);
    }
    if (m_dragVisual) {
        p.setOpacity(p.opacity() * 0.86);
        p.translate(0.0, -2.0);
    }

    const QRectF r = QRectF(rect()).adjusted(2.0, 0.5, -2.0, -0.5);
    const QPainterPath path = roundedPath(r, 9.0, 9.0, 9.0, 9.0);

    // background: hover wash + active elevated pill
    if (m_hoverT > 0.001 && m_activeT < 0.999) {
        QColor hoverBg(255, 255, 255, int(15 * m_hoverT * (1.0 - m_activeT)));
        p.fillPath(path, hoverBg);
    }
    if (m_activeT > 0.001) {
        p.save();
        p.setOpacity(m_activeT);
        QColor base = c.surfaceAlt;
        base.setAlpha(238);
        p.fillPath(path, base);
        p.setPen(QPen(c.border, 1.0));
        p.drawPath(path);
        p.restore();
    }

    const bool narrow = m_vertical ? width() < 104 : ((m_pinned && width() < 78) || width() < 88);
    const bool showClose = closeVisible();
    if (m_pinned) {
        p.save();
        p.setPen(Qt::NoPen);
        QColor pinCol = c.accent;
        pinCol.setAlpha(230);
        p.setBrush(pinCol);
        const qreal dotX = narrow ? r.center().x() + 8.0 : r.left() + 12.0;
        const qreal dotY = narrow ? r.top() + 8.0 : r.bottom() - 8.0;
        p.drawEllipse(QPointF(dotX, dotY), 2.2, 2.2);
        p.restore();
    }
    if (m_split) {
        // Тонкий акцентный маркер вкладки, открытой в разделённом режиме.
        const QRectF bar(r.left() + 8.0, r.top() + 5.0, qMax<qreal>(8.0, r.width() - 16.0), 2.0);
        QColor barCol = c.accent;
        barCol.setAlpha(210);
        p.save();
        p.setPen(Qt::NoPen);
        p.setBrush(barCol);
        p.drawRoundedRect(bar, 1.0, 1.0);
        p.restore();
    }

    const QColor content = mixColor(c.muted, c.text, m_activeT);
    const QColor favColor = mixColor(c.muted, c.text, m_activeT);

    const qreal cy = height() / 2.0;

    qreal iconX;
    if (narrow) iconX = (width() - 16.0) / 2.0;
    else iconX = r.left() + 10.0;

    if (m_loading) {
        QPen pen(c.accent, 1.6);
        pen.setCapStyle(Qt::RoundCap);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        const QRectF spinRect(iconX + 1.5, cy - 6.5, 13.0, 13.0);
        p.drawArc(spinRect, -m_spin * 16, 110 * 16);
    } else {
        QPixmap fav;
        if (!m_icon.isNull()) {
            fav = m_icon.pixmap(QSize(16, 16));
        }
        if (fav.isNull() || fav.width() <= 0) {
            fav = Icons::pixmap(QStringLiteral("globe"), 16, favColor);
        }
        if (!fav.isNull()) {
            const QSize logical = fav.size() / fav.devicePixelRatio();
            const qreal fw = logical.width(), fh = logical.height();
            const QRectF target(iconX + (16.0 - fw) / 2.0, cy - fh / 2.0, fw, fh);
            p.drawPixmap(target, fav, QRectF(0, 0, fav.width(), fav.height()));
        }
    }

    if (!narrow) {
        const qreal textLeft = iconX + 16.0 + 7.0;
        const qreal textRight = r.right() - (showClose ? 26.0 : 10.0);
        QRectF titleRect(textLeft, r.top(), qMax<qreal>(0, textRight - textLeft), r.height());
        if (titleRect.width() > 8.0) {
            QFont f = font();
            f.setPixelSize(m_theme->compact() ? 12 : 13);
            f.setWeight(m_active ? QFont::Medium : QFont::Normal);
            p.setFont(f);
            p.setPen(content);
            const QFontMetricsF fm(f);
            const QString elided = fm.elidedText(m_title, Qt::ElideRight, titleRect.width());
            p.drawText(titleRect, Qt::AlignVCenter | Qt::AlignLeft, elided);
        }
    }

    if (showClose) {
        const qreal vis = qMax(m_activeT, qMax(m_hoverT * 0.75, m_closeT));
        if (vis > 0.02) {
            const QRectF cr = closeRect();
            if (m_vertical && width() < 104) {
                p.save();
                p.setOpacity(qBound(0.0, vis, 1.0));
                p.setPen(QPen(QColor(255, 255, 255, m_closeHover ? 70 : 36), 1.0));
                p.setBrush(QColor(12, 16, 24, m_closeHover ? 220 : 170));
                p.drawEllipse(cr.adjusted(0.5, 0.5, -0.5, -0.5));
                p.restore();
            }
            if (m_closeHover) {
                QColor hb(255, 255, 255, int(24 * m_closeT));
                p.setPen(Qt::NoPen);
                p.setBrush(hb);
                p.drawEllipse(cr.adjusted(0.5, 0.5, -0.5, -0.5));
            }
            const QColor xColor = m_closeHover ? c.text : c.muted;
            const int xIcon = (m_vertical && width() < 104) ? 9 : 12;
            const QPixmap xpm = Icons::pixmap(QStringLiteral("close"), xIcon, xColor);
            if (!xpm.isNull()) {
                const QSize logical = xpm.size() / xpm.devicePixelRatio();
                const QRectF target(cr.center().x() - logical.width() / 2.0,
                                    cr.center().y() - logical.height() / 2.0,
                                    logical.width(), logical.height());
                p.save();
                p.setOpacity(qBound(0.0, vis, 1.0));
                p.drawPixmap(target, xpm, QRectF(0, 0, xpm.width(), xpm.height()));
                p.restore();
            }
        }
    }
}

void TabItem::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        if (closeVisible() && closeRect().contains(event->position())) {
            m_pressedOnClose = true;
            m_pressPending = false;
        } else {
            m_pressedOnClose = false;
            m_pressPending = true;
            m_dragging = false;
            m_pressGlobal = event->globalPosition().toPoint();
        }
        emit activateRequested();
        event->accept();
        return;
    }
    if (event->button() == Qt::MiddleButton) {
        emit closeRequested();
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void TabItem::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && m_dragging) {
        m_dragging = false;
        m_pressPending = false;
        setCursor(Qt::PointingHandCursor);
        emit dragFinished(this, event->globalPosition().toPoint());
        event->accept();
        return;
    }
    m_pressPending = false;
    if (event->button() == Qt::LeftButton && m_pressedOnClose) {
        m_pressedOnClose = false;
        if (closeVisible() && closeRect().contains(event->position())) {
            emit closeRequested();
            return;
        }
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void TabItem::mouseDoubleClickEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && window()) {
        if (window()->isMaximized() || window()->isFullScreen()) window()->showNormal();
        else window()->showMaximized();
        event->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}

void TabItem::mouseMoveEvent(QMouseEvent* event)
{
    const QPoint gp = event->globalPosition().toPoint();
    if ((event->buttons() & Qt::LeftButton) && m_pressPending && !m_pressedOnClose) {
        if ((gp - m_pressGlobal).manhattanLength() >= QApplication::startDragDistance()) {
            m_pressPending = false;
            m_dragging = true;
            setCursor(Qt::ClosedHandCursor);
            emit dragStarted(this);
            emit dragMoved(this, gp);
            event->accept();
            return;
        }
    }
    if (m_dragging) {
        emit dragMoved(this, gp);
        event->accept();
        return;
    }
    const bool over = closeVisible() && closeRect().contains(event->position());
    if (over != m_closeHover) {
        m_closeHover = over;
        animateTo(m_closeAnim, over ? 1.0 : 0.0);
        update();
    }
}

void TabItem::enterEvent(QEnterEvent* event)
{
    QWidget::enterEvent(event);
    m_hover = true;
    animateTo(m_hoverAnim, 1.0);
}

void TabItem::leaveEvent(QEvent* event)
{
    QWidget::leaveEvent(event);
    m_hover = false;
    if (m_closeHover) {
        m_closeHover = false;
        animateTo(m_closeAnim, 0.0);
    }
    animateTo(m_hoverAnim, 0.0);
}

void TabItem::contextMenuEvent(QContextMenuEvent* event)
{
    emit contextMenuRequested(event->globalPos());
    event->accept();
}

/* -------------------------------- FolderItem ------------------------------- */

FolderItem::FolderItem(Theme* theme, const QString& title, QWidget* parent)
    : QWidget(parent), m_theme(theme), m_title(title.trimmed().isEmpty() ? I18n::t(QStringLiteral("Папка")) : title.trimmed())
{
    setAttribute(Qt::WA_Hover, true);
    setMouseTracking(true);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::NoFocus);
    setToolTip(m_title);
    m_hoverAnim = new QVariantAnimation(this);
    m_hoverAnim->setDuration(140);
    m_hoverAnim->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_hoverAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
        m_hoverT = v.toReal();
        update();
    });
}

void FolderItem::setTitle(const QString& title)
{
    const QString t = title.trimmed().isEmpty() ? I18n::t(QStringLiteral("Папка")) : title.trimmed();
    if (m_title == t) return;
    m_title = t;
    update();
}

void FolderItem::setCollapsed(bool collapsed)
{
    if (m_collapsed == collapsed) return;
    m_collapsed = collapsed;
    update();
}

void FolderItem::setCount(int count)
{
    if (m_count == count) return;
    m_count = count;
    setToolTip(m_count > 0 ? I18n::t(QStringLiteral("%1 · вкладок: %2")).arg(m_title).arg(m_count) : m_title);
    update();
}

void FolderItem::setActive(bool active)
{
    if (m_active == active) return;
    m_active = active;
    update();
}

void FolderItem::animateHover(qreal target)
{
    if (!m_theme || !m_theme->animations()) {
        m_hoverAnim->stop();
        m_hoverT = target;
        update();
        return;
    }
    m_hoverAnim->stop();
    m_hoverAnim->setStartValue(m_hoverT);
    m_hoverAnim->setEndValue(target);
    m_hoverAnim->start();
}

void FolderItem::enterEvent(QEnterEvent* event)
{
    QWidget::enterEvent(event);
    animateHover(1.0);
}

void FolderItem::leaveEvent(QEvent* event)
{
    QWidget::leaveEvent(event);
    animateHover(0.0);
}

void FolderItem::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && rect().contains(event->position().toPoint())) {
        emit toggleRequested();
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void FolderItem::contextMenuEvent(QContextMenuEvent* event)
{
    emit contextMenuRequested(event->globalPos());
    event->accept();
}

void FolderItem::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);
    if (!m_theme) return;
    const ThemeColors& c = m_theme->colors();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const QRectF r = QRectF(rect()).adjusted(2.0, 0.5, -2.0, -0.5);
    const QPainterPath path = roundedPath(r, 9.0, 9.0, 9.0, 9.0);
    if (m_active) {
        QColor base = c.surfaceAlt;
        base.setAlpha(205);
        p.fillPath(path, base);
        p.setPen(QPen(c.border, 1.0));
        p.drawPath(path);
    }
    if (m_hoverT > 0.001) {
        p.fillPath(path, QColor(255, 255, 255, int(14 * m_hoverT)));
    }

    const qreal cy = height() / 2.0;
    const QColor fg = mixColor(c.muted, c.text, m_active ? 1.0 : m_hoverT);
    const QPixmap folderPm = Icons::pixmap(QStringLiteral("folder"), 15, m_active ? c.text : c.muted);
    qreal x = r.left() + 9.0;
    if (!folderPm.isNull()) {
        const QSize lg = folderPm.size() / folderPm.devicePixelRatio();
        p.drawPixmap(QPointF(x, cy - lg.height() / 2.0), folderPm);
        x += lg.width() + 7.0;
    }

    qreal rightReserve = 20.0;
    QFont f = font();
    f.setPixelSize(m_theme->compact() ? 11 : 12);
    f.setWeight(QFont::Medium);
    p.setFont(f);
    const QFontMetrics fm(f);

    QString countText;
    if (m_count > 0) {
        countText = QString::number(m_count);
        const qreal cw = qMax<qreal>(18.0, fm.horizontalAdvance(countText) + 12.0);
        const QRectF cr(r.right() - 20.0 - cw, cy - 9.0, cw, 18.0);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, 12));
        p.drawRoundedRect(cr, 6.0, 6.0);
        p.setPen(QColor(c.muted));
        p.drawText(cr, Qt::AlignCenter, countText);
        rightReserve += cw + 4.0;
    }

    const QRectF titleRect(x, r.top(), qMax<qreal>(0, r.right() - rightReserve - x), r.height());
    if (titleRect.width() > 6.0) {
        p.setPen(fg);
        p.drawText(titleRect, Qt::AlignVCenter | Qt::AlignLeft, fm.elidedText(m_title, Qt::ElideRight, titleRect.width()));
    }

    const QPixmap chev = Icons::pixmap(m_collapsed ? QStringLiteral("chevron-right") : QStringLiteral("chevron-down"), 11, c.muted);
    if (!chev.isNull()) {
        const QSize lg = chev.size() / chev.devicePixelRatio();
        p.drawPixmap(QPointF(r.right() - 15.0, cy - lg.height() / 2.0), chev);
    }
}

/* ------------------------------ NewTabButton ------------------------------- */

NewTabButton::NewTabButton(Theme* theme, QWidget* parent)
    : QAbstractButton(parent), m_theme(theme)
{
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::NoFocus);
    setAttribute(Qt::WA_Hover, true);
    setToolTip(I18n::t(QStringLiteral("Новая вкладка (Ctrl+T)")));
    m_hoverAnim = new QVariantAnimation(this);
    m_hoverAnim->setDuration(140);
    m_hoverAnim->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_hoverAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
        m_hoverT = v.toReal();
        update();
    });
}

void NewTabButton::setVertical(bool vertical)
{
    m_vertical = vertical;
    setToolTip(vertical ? I18n::t(QStringLiteral("Новая вкладка (Ctrl+T)")) : I18n::t(QStringLiteral("Новая вкладка (Ctrl+T)")));
    updateGeometry();
    update();
}

QSize NewTabButton::sizeHint() const
{
    return m_vertical ? QSize(220, 36) : QSize(28, 28);
}

void NewTabButton::animateHover(qreal target)
{
    m_hoverAnim->stop();
    if (!m_theme || !m_theme->animations()) {
        m_hoverT = target;
        update();
        return;
    }
    m_hoverAnim->setStartValue(m_hoverT);
    m_hoverAnim->setEndValue(target);
    m_hoverAnim->start();
}

void NewTabButton::enterEvent(QEnterEvent* event)
{
    QAbstractButton::enterEvent(event);
    animateHover(1.0);
}

void NewTabButton::leaveEvent(QEvent* event)
{
    QAbstractButton::leaveEvent(event);
    animateHover(0.0);
}

void NewTabButton::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);
    if (!m_theme) return;
    const ThemeColors& c = m_theme->colors();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const qreal hov = qMax(m_hoverT, isDown() ? 1.0 : 0.0);
    const QColor fg = mixColor(c.muted, c.text, hov);

    if (m_vertical) {
        const QRectF r = QRectF(rect()).adjusted(4.0, 1.0, -4.0, -1.0);
        if (hov > 0.001) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(255, 255, 255, int(14 * hov)));
            p.drawPath(roundedPath(r, 8.0, 8.0, 8.0, 8.0));
        }
        const QPixmap pm = Icons::pixmap(QStringLiteral("plus"), 16, fg);
        if (width() < 132) {
            if (!pm.isNull()) {
                const QSize lg = pm.size() / pm.devicePixelRatio();
                p.drawPixmap(QPointF(r.center().x() - lg.width() / 2.0,
                                     r.center().y() - lg.height() / 2.0), pm);
            }
        } else {
            if (!pm.isNull()) {
                const QSize lg = pm.size() / pm.devicePixelRatio();
                p.drawPixmap(QPointF(r.left() + 12.0, r.center().y() - lg.height() / 2.0), pm);
            }
            QFont f = font();
            f.setPixelSize(12);
            f.setWeight(QFont::Normal);
            p.setFont(f);
            p.setPen(fg);
            p.drawText(QRectF(r.left() + 38.0, r.top(), r.width() - 44.0, r.height()),
                       Qt::AlignVCenter | Qt::AlignLeft, I18n::t(QStringLiteral("Новая вкладка")));
        }
    } else {
        const QRectF r = QRectF(rect()).adjusted(2.0, 2.0, -2.0, -2.0);
        if (hov > 0.001) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(255, 255, 255, int(18 * hov)));
            p.drawPath(roundedPath(r, 8.0, 8.0, 8.0, 8.0));
        }
        const QPixmap pm = Icons::pixmap(QStringLiteral("plus"), 16, fg);
        if (!pm.isNull()) {
            const QSize lg = pm.size() / pm.devicePixelRatio();
            p.drawPixmap(QPointF(rect().center().x() - lg.width() / 2.0,
                                 rect().center().y() - lg.height() / 2.0), pm);
        }
    }
}

/* --------------------------------- TabStrip -------------------------------- */

TabStrip::TabStrip(Theme* theme, bool vertical, QWidget* parent)
    : QWidget(parent), m_theme(theme), m_vertical(vertical)
{
    setAttribute(Qt::WA_TranslucentBackground, true);
    setFocusPolicy(Qt::NoFocus);
    m_newButton = new NewTabButton(theme, this);
    m_newButton->setVertical(m_vertical);
    connect(m_newButton, &QAbstractButton::clicked, this, &TabStrip::newTabRequested);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
}

void TabStrip::setVertical(bool vertical)
{
    if (m_vertical == vertical) return;
    m_vertical = vertical;
    for (TabItem* item : std::as_const(m_items)) item->setVertical(vertical);
    m_newButton->setVertical(vertical);
    relayout();
    updateGeometry();
    update();
}

TabItem* TabStrip::addItem(const QString& title, const QIcon& icon, bool loading)
{
    auto* item = new TabItem(m_theme, this);
    item->setVertical(m_vertical);
    item->setTitle(title);
    item->setIcon(icon);
    item->setLoading(loading);
    m_items.append(item);
    connect(item, &TabItem::activateRequested, this, [this, item]() {
        if (m_items.contains(item)) emit tabActivated(item);
    });
    connect(item, &TabItem::closeRequested, this, [this, item]() {
        if (m_items.contains(item)) emit tabCloseRequested(item);
    });
    connect(item, &TabItem::contextMenuRequested, this, [this, item](const QPoint& gp) {
        if (m_items.contains(item)) emit tabContextMenuRequested(item, gp);
    });
    connect(item, &TabItem::dragStarted, this, [this](TabItem* it) { onItemDragStarted(it); });
    connect(item, &TabItem::dragMoved, this, [this](TabItem* it, const QPoint& gp) { onItemDragMoved(it, gp); });
    connect(item, &TabItem::dragFinished, this, [this](TabItem* it, const QPoint& gp) { onItemDragFinished(it, gp); });
    m_animateLayout = true;
    relayout();
    m_animateLayout = false;
    item->playAppear();
    updateGeometry();
    return item;
}

bool TabStrip::canMoveItem(TabItem* item, int delta) const
{
    if (!item || !m_items.contains(item) || delta == 0) return false;
    const QList<TabItem*> sibs = siblingsOf(item);
    if (sibs.isEmpty()) return false;
    int idx = 0;
    for (TabItem* s : m_items) {
        if (s == item) break;
        if (sibs.contains(s)) ++idx;
    }
    const int target = idx + delta;
    return target >= 0 && target < sibs.size();
}

void TabStrip::moveItemStep(TabItem* item, int delta)
{
    if (!canMoveItem(item, delta)) return;
    const QList<TabItem*> sibs = siblingsOf(item);
    int idx = 0;
    for (TabItem* s : m_items) {
        if (s == item) break;
        if (sibs.contains(s)) ++idx;
    }
    const int target = idx + delta;
    const QList<TabItem*> beforeOrder = m_items;
    m_items.removeOne(item);
    if (target < sibs.size()) {
        const int pos = m_items.indexOf(sibs.at(target));
        m_items.insert(pos < 0 ? m_items.size() : pos, item);
    } else {
        const int pos = m_items.indexOf(sibs.last());
        m_items.insert(pos < 0 ? m_items.size() : pos + 1, item);
    }
    if (beforeOrder == m_items) return;
    m_animateLayout = true;
    relayout();
    m_animateLayout = false;
    updateGeometry();
    update();
    emit itemsReordered();
}

void TabStrip::removeItem(TabItem* item)
{
    const int idx = m_items.indexOf(item);
    if (idx < 0) return;
    FolderItem* folder = m_itemFolders.take(item);
    m_pinned.remove(item);
    m_items.removeAt(idx);
    if (m_currentIndex == idx) m_currentIndex = -1;
    else if (m_currentIndex > idx) --m_currentIndex;
    if (folder) {
        folder->setCount(itemsInFolder(folder).size());
        if (itemsInFolder(folder).isEmpty() && m_folders.contains(folder)) {
            m_folders.removeAll(folder);
            folder->hide();
            folder->deleteLater();
        }
    }
    item->hide();
    item->deleteLater();
    relayout();
    updateGeometry();
}

FolderItem* TabStrip::addFolder(const QString& title)
{
    auto* folder = new FolderItem(m_theme, title, this);
    m_folders.append(folder);
    connect(folder, &FolderItem::toggleRequested, this, [this, folder]() {
        if (!m_folders.contains(folder)) return;
        setFolderCollapsed(folder, !folder->isCollapsed());
        emit folderToggled(folder);
    });
    connect(folder, &FolderItem::contextMenuRequested, this, [this, folder](const QPoint& gp) {
        if (m_folders.contains(folder)) emit folderContextMenuRequested(folder, gp);
    });
    folder->show();
    relayout();
    updateGeometry();
    return folder;
}

void TabStrip::removeFolder(FolderItem* folder)
{
    if (!folder || !m_folders.contains(folder)) return;
    for (TabItem* item : m_items) {
        if (m_itemFolders.value(item, nullptr) == folder) m_itemFolders.remove(item);
    }
    m_folders.removeAll(folder);
    folder->hide();
    folder->deleteLater();
    relayout();
    updateGeometry();
}

void TabStrip::setFolderTitle(FolderItem* folder, const QString& title)
{
    if (!folder) return;
    folder->setTitle(title);
    folder->setCount(itemsInFolder(folder).size());
    relayout();
}

void TabStrip::setFolderCollapsed(FolderItem* folder, bool collapsed)
{
    if (!folder) return;
    folder->setCollapsed(collapsed);
    relayout();
    updateGeometry();
    update();
}

void TabStrip::setItemPinned(TabItem* item, bool pinned)
{
    if (!item || !m_items.contains(item)) return;
    if (pinned) m_pinned.insert(item);
    else m_pinned.remove(item);
    item->setPinned(pinned);
    relayout();
    updateGeometry();
    update();
}

bool TabStrip::isItemPinned(TabItem* item) const
{
    return item && m_pinned.contains(item);
}

void TabStrip::setItemFolder(TabItem* item, FolderItem* folder)
{
    if (!item || !m_items.contains(item)) return;
    if (folder && !m_folders.contains(folder)) return;
    FolderItem* old = m_itemFolders.value(item, nullptr);
    if (old == folder) return;
    if (old) {
        m_itemFolders.remove(item);
        old->setCount(itemsInFolder(old).size());
    }
    if (folder) {
        m_itemFolders.insert(item, folder);
        folder->setCount(itemsInFolder(folder).size());
    }
    relayout();
    updateGeometry();
    update();
}

FolderItem* TabStrip::folderOf(TabItem* item) const
{
    return m_itemFolders.value(item, nullptr);
}

QList<TabItem*> TabStrip::itemsInFolder(FolderItem* folder) const
{
    QList<TabItem*> out;
    if (!folder) return out;
    for (TabItem* item : m_items) {
        if (m_itemFolders.value(item, nullptr) == folder) out << item;
    }
    return out;
}

TabItem* TabStrip::itemAt(int index) const
{
    if (index < 0 || index >= m_items.size()) return nullptr;
    return m_items.at(index);
}

void TabStrip::setCurrentIndex(int index)
{
    if (index < -1 || index >= m_items.size()) return;
    m_currentIndex = index;
    for (int i = 0; i < m_items.size(); ++i) {
        m_items.at(i)->setActive(i == index);
    }
    TabItem* cur = itemAt(index);
    for (FolderItem* f : std::as_const(m_folders)) {
        f->setActive(cur && m_itemFolders.value(cur, nullptr) == f);
    }
    update();
}

int TabStrip::verticalRequiredHeight() const
{
    int n = 0;
    QSet<FolderItem*> placed;
    for (TabItem* item : m_items) {
        FolderItem* f = m_itemFolders.value(item, nullptr);
        if (!f) { ++n; continue; }
        if (placed.contains(f)) continue;
        placed.insert(f);
        ++n;
        if (!f->isCollapsed()) {
            n += itemsInFolder(f).size();
        }
    }
    return 6 + n * 40 + 42 + 6;
}

QSize TabStrip::sizeHint() const
{
    if (m_vertical) return QSize(236, verticalRequiredHeight());
    return QSize(m_items.size() * 190 + m_folders.size() * 60 + 36, 38);
}

QSize TabStrip::minimumSizeHint() const
{
    if (m_vertical) return QSize(30, verticalRequiredHeight());
    return QSize(72, 34);
}

void TabStrip::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    relayout();
}

void TabStrip::relayout()
{
    if (!m_newButton) return;

    struct Entry { QWidget* w; bool folder; TabItem* item; };
    QList<Entry> entries;
    QSet<FolderItem*> placed;
    // Закреплённые вкладки всегда первыми, как Essentials в Zen.
    for (TabItem* item : std::as_const(m_items)) {
        if (m_pinned.contains(item)) entries.append({ item, false, item });
    }
    for (TabItem* item : std::as_const(m_items)) {
        if (m_pinned.contains(item)) continue;
        FolderItem* f = m_itemFolders.value(item, nullptr);
        if (!f) {
            entries.append({ item, false, item });
            continue;
        }
        if (placed.contains(f)) continue;
        placed.insert(f);
        entries.append({ f, true, nullptr });
        if (!f->isCollapsed()) {
            for (TabItem* member : m_items) {
                if (m_pinned.contains(member)) continue;
                if (m_itemFolders.value(member, nullptr) == f) entries.append({ member, false, member });
            }
        }
    }
    for (FolderItem* f : std::as_const(m_folders)) {
        if (!placed.contains(f)) entries.append({ f, true, nullptr });
    }

    QHash<QWidget*, QRect> oldGeos;
    if (m_animateLayout) {
        for (const Entry& e : entries) {
            if (e.w != m_dragItem && e.w->isVisible()
                && e.w->width() > 0 && e.w->height() > 0) {
                oldGeos.insert(e.w, e.w->geometry());
            }
        }
    }

    for (TabItem* item : std::as_const(m_items)) item->hide();
    for (FolderItem* f : std::as_const(m_folders)) f->hide();
    for (const Entry& e : entries) e.w->show();

    if (m_vertical) {
        const int w = qMax(0, width() - 8);
        const bool compactRail = w < 96;
        int y = 6;
        for (const Entry& e : entries) {
            QRect target;
            if (e.folder) {
                target = QRect(4, y, w, 36);
            } else {
                const bool member = m_itemFolders.value(e.item, nullptr) != nullptr;
                const int indent = (!compactRail && member) ? 14 : 0;
                target = QRect(4 + indent, y, qMax(22, w - indent), 36);
            }
            setAnimatedGeometry(e.w, target, oldGeos);
            y += 40;
        }
        m_newButton->setGeometry(4, y, w, 36);
        m_newButton->raise();
        const int needed = y + 36 + 6;
        if (minimumHeight() != needed) setMinimumHeight(needed);
        updateGeometry();
        return;
    }

    const int h = height();
    const int itemH = qBound(26, h - 8, 38);
    const int y = (h - itemH) / 2;
    const int avail = qMax(0, width() - 38);
    qreal totalWeight = 0.0;
    for (const Entry& e : entries) {
        const bool pin = e.item && m_pinned.contains(e.item);
        totalWeight += pin ? 0.30 : (e.folder ? 1.35 : 1.0);
    }
    qreal unit = 0.0;
    if (totalWeight > 0.0) unit = avail / totalWeight;
    int x = 2;
    for (const Entry& e : entries) {
        const bool pin = e.item && m_pinned.contains(e.item);
        int w = qRound(unit * (pin ? 0.30 : (e.folder ? 1.35 : 1.0)));
        if (pin) w = qBound(28, w, 42);
        else if (e.folder) w = qBound(84, qMin(168, w), 168);
        else w = qBound(28, qMin(228, w), 228);
        if (x + w > width() - 34) w = qMax(0, width() - 34 - x);
        if (w > 0) setAnimatedGeometry(e.w, QRect(x, y, w, itemH), oldGeos);
        x += w;
    }
    const int nb = 28;
    int nbx = x + 2;
    if (nbx + nb > width() - 2) nbx = qMax(0, width() - nb - 2);
    m_newButton->setGeometry(nbx, (h - nb) / 2, nb, nb);
    m_newButton->raise();
    if (minimumHeight() != 0) setMinimumHeight(0);
}

void TabStrip::setAnimatedGeometry(QWidget* w, const QRect& target, const QHash<QWidget*, QRect>& oldGeos)
{
    if (!w) return;
    auto it = m_geomAnims.find(w);
    if (it != m_geomAnims.end()) {
        if (it.value()) {
            it.value()->stop();
            it.value()->deleteLater();
        }
        m_geomAnims.erase(it);
    }
    const bool hasOld = oldGeos.contains(w);
    const QRect start = hasOld ? oldGeos.value(w) : QRect();
    const bool canAnimate = m_animateLayout && m_theme && m_theme->animations()
        && hasOld && start.isValid() && start != target
        && w != m_dragItem && target.width() > 0 && target.height() > 0;
    if (!canAnimate) {
        w->setGeometry(target);
        return;
    }
    w->setGeometry(start);
    auto* anim = new QVariantAnimation(this);
    anim->setDuration(190);
    anim->setEasingCurve(QEasingCurve::OutCubic);
    anim->setStartValue(start);
    anim->setEndValue(target);
    QPointer<QWidget> guard(w);
    connect(anim, &QVariantAnimation::valueChanged, this, [guard](const QVariant& v) {
        if (guard) guard->setGeometry(v.toRect());
    });
    connect(anim, &QVariantAnimation::finished, this, [this, anim]() {
        for (auto it = m_geomAnims.begin(); it != m_geomAnims.end(); ++it) {
            if (it.value() == anim) {
                m_geomAnims.erase(it);
                break;
            }
        }
        anim->deleteLater();
    });
    m_geomAnims.insert(w, anim);
    anim->start();
}

QList<TabItem*> TabStrip::siblingsOf(TabItem* item) const
{
    QList<TabItem*> out;
    if (!item || !m_items.contains(item)) return out;
    const bool pinned = m_pinned.contains(item);
    FolderItem* folder = m_itemFolders.value(item, nullptr);
    for (TabItem* it : m_items) {
        if (it == item) continue;
        if (m_pinned.contains(it) != pinned) continue;
        if (m_itemFolders.value(it, nullptr) != folder) continue;
        if (!it->isVisible() || it->width() < 2) continue;
        out.append(it);
    }
    return out;
}

int TabStrip::insertionIndexAt(TabItem* item, const QPoint& localCenter, QRectF* indicator) const
{
    if (indicator) *indicator = QRectF();
    const QList<TabItem*> sibs = siblingsOf(item);
    if (sibs.isEmpty()) return 0;
    int idx = 0;
    if (m_vertical) {
        for (TabItem* s : sibs) {
            if (localCenter.y() > s->geometry().center().y()) ++idx;
        }
        if (indicator) {
            const int y = idx < sibs.size() ? sibs.at(idx)->geometry().top()
                                            : sibs.last()->geometry().bottom() + 1;
            *indicator = QRectF(10.0, y - 1.5, qMax(20, width() - 20), 3.0);
        }
    } else {
        for (TabItem* s : sibs) {
            if (localCenter.x() > s->geometry().center().x()) ++idx;
        }
        if (indicator) {
            const int x = idx < sibs.size() ? sibs.at(idx)->geometry().left()
                                            : sibs.last()->geometry().right() + 1;
            const int top = qMax(3, sibs.first()->geometry().top() + 2);
            const int bottom = qMin(height() - 3, sibs.first()->geometry().bottom() - 2);
            *indicator = QRectF(x - 1.5, top, 3.0, qMax(8, bottom - top));
        }
    }
    return idx;
}

void TabStrip::onItemDragStarted(TabItem* item)
{
    if (!item || !m_items.contains(item) || m_dragItem) return;
    m_dragItem = item;
    m_dragGrab = QCursor::pos() - item->mapToGlobal(QPoint(0, 0));
    m_dragInsertIndex = -1;
    m_dragIndicator = QRectF();
    item->setDragVisual(true);
    item->raise();
    m_animateLayout = false;
    update();
}

void TabStrip::onItemDragMoved(TabItem* item, const QPoint& globalPos)
{
    if (!item || item != m_dragItem) return;
    const QPoint local = mapFromGlobal(globalPos);
    QRect target = item->geometry();
    if (m_vertical) {
        const int maxY = qMax(4, height() - target.height() - 4);
        target.moveTop(qBound(4, local.y() - m_dragGrab.y(), maxY));
    } else {
        const int maxX = qMax(0, width() - target.width());
        target.moveLeft(qBound(0, local.x() - m_dragGrab.x(), maxX));
    }
    item->setGeometry(target);
    QRectF ind;
    m_dragInsertIndex = insertionIndexAt(item, target.center(), &ind);
    m_dragIndicator = ind;
    update();
}

void TabStrip::onItemDragFinished(TabItem* item, const QPoint& globalPos)
{
    Q_UNUSED(globalPos);
    if (!item || item != m_dragItem) return;
    QRectF ind;
    const int insert = insertionIndexAt(item, item->geometry().center(), &ind);
    m_dragInsertIndex = insert;
    m_dragIndicator = ind;

    const QList<TabItem*> sibs = siblingsOf(item);
    const QList<TabItem*> beforeOrder = m_items;
    if (!sibs.isEmpty()) {
        m_items.removeOne(item);
        if (insert < sibs.size()) {
            const int pos = m_items.indexOf(sibs.at(insert));
            m_items.insert(pos < 0 ? m_items.size() : pos, item);
        } else {
            const int pos = m_items.indexOf(sibs.last());
            m_items.insert(pos < 0 ? m_items.size() : pos + 1, item);
        }
    }
    const bool changed = (beforeOrder != m_items);
    item->setDragVisual(false);
    m_dragItem = nullptr;
    m_dragInsertIndex = -1;
    m_dragIndicator = QRectF();
    m_animateLayout = true;
    relayout();
    m_animateLayout = false;
    updateGeometry();
    update();
    if (changed) emit itemsReordered();
}

void TabStrip::paintEvent(QPaintEvent* event)
{
    QWidget::paintEvent(event);
    if (!m_dragItem || m_dragInsertIndex < 0 || m_dragIndicator.isNull() || !m_theme) return;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    QColor col = m_theme->colors().accent;
    col.setAlpha(235);
    p.setPen(Qt::NoPen);
    p.setBrush(col);
    p.drawRoundedRect(m_dragIndicator, 2.0, 2.0);
}

void TabStrip::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && window() && window()->windowHandle()) {
        window()->windowHandle()->startSystemMove();
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void TabStrip::mouseDoubleClickEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && window()) {
        if (window()->isMaximized() || window()->isFullScreen()) window()->showNormal();
        else window()->showMaximized();
        event->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}
