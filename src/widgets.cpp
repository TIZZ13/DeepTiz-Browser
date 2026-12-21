#include "widgets.h"
#include "icons.h"
#include "theme.h"

#include <QEnterEvent>
#include <QFocusEvent>
#include <QFontMetricsF>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QTimer>
#include <QWindow>

QPainterPath roundedPath(const QRectF& r, qreal tl, qreal tr, qreal br, qreal bl)
{
    QPainterPath path;
    if (r.width() <= 0 || r.height() <= 0) return path;
    const qreal maxR = qMin(r.width(), r.height()) / 2.0;
    tl = qBound(0.0, tl, maxR);
    tr = qBound(0.0, tr, maxR);
    br = qBound(0.0, br, maxR);
    bl = qBound(0.0, bl, maxR);

    path.moveTo(r.left() + tl, r.top());
    path.lineTo(r.right() - tr, r.top());
    if (tr > 0) path.arcTo(QRectF(r.right() - 2 * tr, r.top(), 2 * tr, 2 * tr), 90, -90);
    else path.lineTo(r.right(), r.top());
    path.lineTo(r.right(), r.bottom() - br);
    if (br > 0) path.arcTo(QRectF(r.right() - 2 * br, r.bottom() - 2 * br, 2 * br, 2 * br), 0, -90);
    else path.lineTo(r.right(), r.bottom());
    path.lineTo(r.left() + bl, r.bottom());
    if (bl > 0) path.arcTo(QRectF(r.left(), r.bottom() - 2 * bl, 2 * bl, 2 * bl), 270, -90);
    else path.lineTo(r.left(), r.bottom());
    path.lineTo(r.left(), r.top() + tl);
    if (tl > 0) path.arcTo(QRectF(r.left(), r.top(), 2 * tl, 2 * tl), 180, -90);
    else path.lineTo(r.left(), r.top());
    path.closeSubpath();
    return path;
}

/* ------------------------------ IconButton ------------------------------ */

IconButton::IconButton(const QString& iconName, const QColor& normal, const QColor& active,
                       const QString& tip, int iconSize, QWidget* parent)
    : QAbstractButton(parent), m_icon(iconName), m_normal(normal), m_active(active), m_iconSize(iconSize)
{
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::NoFocus);
    setAttribute(Qt::WA_Hover, true);
    setIconSize(m_iconSize);
    if (!tip.isEmpty()) setToolTip(tip);
    m_anim = new QVariantAnimation(this);
    m_anim->setDuration(120);
    m_anim->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_anim, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
        m_hover = v.toReal();
        update();
    });
}

void IconButton::setIconName(const QString& name)
{
    m_icon = name;
    m_hasCustomPixmap = false;
    update();
}

void IconButton::setIconPixmap(const QPixmap& pm)
{
    m_customPixmap = pm;
    m_hasCustomPixmap = !pm.isNull();
    update();
}

void IconButton::setColors(const QColor& normal, const QColor& active)
{
    m_normal = normal;
    m_active = active;
    update();
}

void IconButton::setIconSize(int size)
{
    m_iconSize = size;
    update();
}

void IconButton::setButtonSize(int w, int h)
{
    m_size = QSize(w, h);
    setFixedSize(w, h);
    updateGeometry();
}

void IconButton::animateHover(qreal target)
{
    m_anim->stop();
    m_anim->setStartValue(m_hover);
    m_anim->setEndValue(target);
    m_anim->start();
}

void IconButton::enterEvent(QEnterEvent* event)
{
    QAbstractButton::enterEvent(event);
    animateHover(1.0);
}

void IconButton::leaveEvent(QEvent* event)
{
    QAbstractButton::leaveEvent(event);
    animateHover(0.0);
}

void IconButton::setProgress(qreal p, const QColor& color)
{
    const qreal np = p < 0.0 ? -1.0 : qBound(0.0, p, 1.0);
    if (qFuzzyCompare(m_progress + 1.0, np + 1.0) && m_progressColor == color) return;
    m_progress = np;
    m_progressColor = color;
    update();
}

void IconButton::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QRectF r = rect().adjusted(0.5, 0.5, -0.5, -0.5);
    const qreal hover = m_hover;

    if (hover > 0.001 || isChecked() || isDown()) {
        QColor bg;
        if (m_dangerHover && (hover > 0.001 || isDown())) {
            bg = QColor(180, 90, 90, int(185 * qMax(hover, isDown() ? 1.0 : 0.0)));
        } else if (isChecked()) {
            bg = m_active;
            bg.setAlpha(int(46 + 20 * hover));
        } else {
            bg = QColor(255, 255, 255, int((m_bgAlpha > 0 ? m_bgAlpha : 20) * qMax(hover, isDown() ? 1.0 : 0.0)));
        }
        p.setPen(Qt::NoPen);
        p.setBrush(bg);
        p.drawPath(roundedPath(r, m_radius, m_radius, m_radius, m_radius));
    }

    QColor iconColor;
    if (!isEnabled()) {
        iconColor = m_normal;
        iconColor.setAlpha(95);
    } else if (m_dangerHover && hover > 0.4) {
        iconColor = Qt::white;
    } else if (isChecked()) {
        iconColor = m_active;
    } else {
        iconColor = m_normal;
    }
    QPixmap pm = m_hasCustomPixmap ? m_customPixmap : Icons::pixmap(m_icon, m_iconSize, iconColor);
    if (m_hasCustomPixmap && !pm.isNull()) {
        QSize sz = pm.size() / pm.devicePixelRatio();
        if (sz.width() > m_iconSize || sz.height() > m_iconSize)
            sz.scale(m_iconSize, m_iconSize, Qt::KeepAspectRatio);
        QPixmap scaled = pm.scaled(sz * pm.devicePixelRatio(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
        scaled.setDevicePixelRatio(pm.devicePixelRatio());
        pm = scaled;
    }
    const QPointF center = QRectF(rect()).center();
    const QSize logical = pm.size() / pm.devicePixelRatio();
    const QRectF target(center.x() - logical.width() / 2.0, center.y() - logical.height() / 2.0,
                        logical.width(), logical.height());
    p.drawPixmap(target, pm, QRectF(0, 0, pm.width(), pm.height()));
    if (m_progress >= 0.0) {
        const QRectF track(r.left() + 6.0, r.bottom() - 4.2, qMax<qreal>(4.0, r.width() - 12.0), 2.2);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, 26));
        p.drawRoundedRect(track, 1.1, 1.1);
        const qreal fw = track.width() * m_progress;
        if (fw > 0.4) {
            p.setBrush(m_progressColor.isValid() ? m_progressColor : m_active);
            p.drawRoundedRect(QRectF(track.left(), track.top(), qMax<qreal>(1.6, fw), track.height()), 1.1, 1.1);
        }
    }
}

/* ------------------------------ PanelWidget ------------------------------ */

PanelWidget::PanelWidget(Theme* theme, QWidget* parent)
    : QWidget(parent), m_theme(theme)
{
    setAttribute(Qt::WA_TranslucentBackground, true);
}

void PanelWidget::setCorners(qreal tl, qreal tr, qreal br, qreal bl)
{
    m_tl = tl; m_tr = tr; m_br = br; m_bl = bl;
    update();
}

void PanelWidget::setBorderEdges(bool top, bool bottom, bool left, bool right)
{
    m_top = top; m_bottom = bottom; m_left = left; m_right = right;
    update();
}

void PanelWidget::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);
    if (!m_theme) return;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const ThemeColors& c = m_theme->colors();
    const QRectF r = QRectF(rect());
    const QPainterPath path = roundedPath(r, m_tl, m_tr, m_br, m_bl);

    QColor base = m_alt ? c.surfaceAlt : c.surface;
    if (m_opacity < 0.999) base.setAlpha(qBound(0, int(base.alpha() * m_opacity), 255));
    p.fillPath(path, base);
    if (m_tint.isValid()) {
        QColor tint = m_tint;
        if (m_opacity < 0.999) tint.setAlpha(qBound(0, int(tint.alpha() * m_opacity), 255));
        p.fillPath(path, tint);
    }

    if (m_top || m_bottom || m_left || m_right) {
        p.setPen(QPen(c.border, 1.0));
        const qreal x0 = r.left() + 0.5, x1 = r.right() - 0.5, y0 = r.top() + 0.5, y1 = r.bottom() - 0.5;
        if (m_top) p.drawLine(QPointF(x0 + m_tl, y0), QPointF(x1 - m_tr, y0));
        if (m_bottom) p.drawLine(QPointF(x0 + m_bl, y1), QPointF(x1 - m_br, y1));
        if (m_left) p.drawLine(QPointF(x0, y0 + m_tl), QPointF(x0, y1 - m_bl));
        if (m_right) p.drawLine(QPointF(x1, y0 + m_tr), QPointF(x1, y1 - m_br));
    }
}

/* ------------------------------- DragPanel ------------------------------- */

DragPanel::DragPanel(QWidget* parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_TranslucentBackground, true);
}

void DragPanel::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && window() && window()->windowHandle()) {
        window()->windowHandle()->startSystemMove();
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void DragPanel::mouseDoubleClickEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && window()) {
        if (window()->isMaximized() || window()->isFullScreen()) window()->showNormal();
        else window()->showMaximized();
        event->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}

/* ----------------------------- TypingLineEdit ----------------------------- */

namespace {
constexpr qint64 kTypingDurationMs = 170;
}

TypingLineEdit::TypingLineEdit(QWidget* parent)
    : QLineEdit(parent)
{
    m_timer = new QTimer(this);
    m_timer->setInterval(16);
    connect(m_timer, &QTimer::timeout, this, &TypingLineEdit::onTick);
}

void TypingLineEdit::setTypingAnimationEnabled(bool enabled)
{
    m_enabled = enabled;
    if (!enabled) finishAnimation();
}

void TypingLineEdit::setTypingStyle(const QString& style)
{
    m_style = style.isEmpty() ? QStringLiteral("rise") : style;
}

void TypingLineEdit::finishAnimation()
{
    if (!m_animating) return;
    m_animating = false;
    m_timer->stop();
    setPalette(m_savedPalette);
    m_animStart = 0;
    m_animLen = 0;
}

void TypingLineEdit::onTick()
{
    if (!m_animating) {
        m_timer->stop();
        return;
    }
    if (m_clock.elapsed() >= kTypingDurationMs) {
        finishAnimation();
    }
    update();
}

void TypingLineEdit::startAnimation(int start, int length)
{
    if (!m_enabled || length <= 0 || start < 0) return;
    if (m_animating) finishAnimation();
    m_savedPalette = palette();
    m_textColor = m_savedPalette.color(QPalette::Text);
    if (m_textColor.alpha() == 0) {
        m_textColor = m_savedPalette.color(QPalette::WindowText);
    }
    QPalette transparent = m_savedPalette;
    transparent.setColor(QPalette::Text, QColor(0, 0, 0, 0));
    setPalette(transparent);
    m_animStart = start;
    m_animLen = length;
    m_animating = true;
    m_clock.restart();
    m_timer->start();
    update();
}

void TypingLineEdit::keyPressEvent(QKeyEvent* event)
{
    const QString before = text();
    const bool hadSelection = hasSelectedText();
    const QString typed = event->text();
    const bool modifiersBlocked = (event->modifiers() & (Qt::ControlModifier | Qt::MetaModifier | Qt::AltModifier)) != 0;
    bool printable = !modifiersBlocked && !typed.isEmpty();
    if (printable) {
        for (const QChar ch : typed) {
            if (!ch.isPrint()) { printable = false; break; }
        }
    }
    if (printable) {
        switch (event->key()) {
        case Qt::Key_Return: case Qt::Key_Enter: case Qt::Key_Tab:
        case Qt::Key_Backtab: case Qt::Key_Escape: case Qt::Key_Backspace:
        case Qt::Key_Delete: case Qt::Key_Left: case Qt::Key_Right:
        case Qt::Key_Up: case Qt::Key_Down: case Qt::Key_Home:
        case Qt::Key_End: case Qt::Key_PageUp: case Qt::Key_PageDown:
            printable = false;
            break;
        default:
            break;
        }
    }

    if (m_animating) finishAnimation();
    QLineEdit::keyPressEvent(event);

    if (!m_enabled || !printable || hadSelection) return;
    const QString after = text();
    if (after.size() <= before.size()) return;
    int prefix = 0;
    const int maxPrefix = qMin(before.size(), after.size());
    while (prefix < maxPrefix && before.at(prefix) == after.at(prefix)) ++prefix;
    int suffix = 0;
    while (suffix < before.size() - prefix && suffix < after.size() - prefix
           && before.at(before.size() - 1 - suffix) == after.at(after.size() - 1 - suffix)) {
        ++suffix;
    }
    const int inserted = after.size() - prefix - suffix;
    if (inserted > 0) {
        startAnimation(prefix, inserted);
    }
}

void TypingLineEdit::inputMethodEvent(QInputMethodEvent* event)
{
    if (m_animating) finishAnimation();
    QLineEdit::inputMethodEvent(event);
}

void TypingLineEdit::focusOutEvent(QFocusEvent* event)
{
    if (m_animating) finishAnimation();
    QLineEdit::focusOutEvent(event);
}

void TypingLineEdit::paintEvent(QPaintEvent* event)
{
    if (!m_animating) {
        QLineEdit::paintEvent(event);
        return;
    }
    const qint64 elapsed = m_clock.elapsed();
    if (elapsed >= kTypingDurationMs) {
        finishAnimation();
        QLineEdit::paintEvent(event);
        return;
    }

    // Базовый QLineEdit рисует фон, выделение и курсор; текст прозрачный
    // (палитра Text = alpha 0), поэтому буквы рисуем поверх сами.
    QLineEdit::paintEvent(event);

    const QString text = this->text();
    if (text.isEmpty()) return;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);
    p.setFont(font());
    const QFontMetricsF fm(font());

    const QRect cr = cursorRect();
    const int cursorPos = this->cursorPosition();
    const int anchorPos = qBound(0, cursorPos, text.size());
    const qreal cursorX = cr.x();
    const qreal baseline = cr.top() + fm.ascent();
    const qreal originX = cursorX - fm.horizontalAdvance(text.left(anchorPos));

    const qreal t = qBound(0.0, static_cast<qreal>(elapsed) / static_cast<qreal>(kTypingDurationMs), 1.0);
    const qreal eased = 1.0 - qPow(1.0 - t, 3.0);
    qreal scale = 0.92 + 0.08 * eased;
    qreal rise = (1.0 - eased) * 2.6;
    qreal alphaT = t;
    if (m_style == QLatin1String("wave")) {
        const qreal w = qSin(t * 3.141592653589793);
        scale = 0.90 + 0.10 * t;
        rise = -w * 3.6;
        alphaT = qMin(1.0, t * 1.7);
    } else if (m_style == QLatin1String("pop")) {
        const qreal c1 = 1.70158;
        const qreal c3 = c1 + 1.0;
        const qreal p = 1.0 + c3 * qPow(t - 1.0, 3.0) + c1 * qPow(t - 1.0, 2.0);
        scale = 0.70 + 0.30 * p;
        rise = 0.0;
        alphaT = qMin(1.0, t * 2.2);
    } else if (m_style == QLatin1String("typewriter")) {
        scale = 1.0;
        rise = 0.0;
        alphaT = 1.0;
    } else if (m_style == QLatin1String("glow")) {
        scale = 0.96 + 0.04 * eased;
        rise = (1.0 - eased) * 1.4;
    }

    p.setClipRect(rect().adjusted(0, 0, 0, 0));
    qreal x = originX;
    const int animEnd = m_animStart + m_animLen;
    for (int i = 0; i < text.size();) {
        int step = 1;
        if (text.at(i).isHighSurrogate() && i + 1 < text.size() && text.at(i + 1).isLowSurrogate()) step = 2;
        const QString grapheme = text.mid(i, step);
        const qreal width = fm.horizontalAdvance(grapheme);
        const bool animated = i >= m_animStart && i < animEnd;
        p.save();
        QColor col = m_textColor;
        if (animated) {
            col.setAlpha(qBound(0, static_cast<int>(m_textColor.alpha() * alphaT), 255));
            p.setPen(col);
            if (m_style == QLatin1String("typewriter")) {
                p.setClipRect(QRectF(x, 0.0, width * t + 0.5, height()));
                p.drawText(QPointF(x, baseline), grapheme);
            } else {
                p.translate(x + width / 2.0, baseline + rise);
                p.scale(scale, scale);
                p.drawText(QPointF(-width / 2.0, 0.0), grapheme);
            }
        } else {
            p.setPen(col);
            p.drawText(QPointF(x, baseline), grapheme);
        }
        p.restore();
        x += width;
        i += step;
    }

    // Курсор на время анимации (базовый мог стать прозрачным вместе с текстом).
    if (hasFocus() && !hasSelectedText()) {
        QColor caret = m_textColor;
        const qreal caretH = qMin<qreal>(height() - 4.0, fm.height());
        p.fillRect(QRectF(cr.x(), (height() - caretH) / 2.0, 1.5, caretH), caret);
    }
}
