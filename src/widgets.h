#pragma once

#include <QAbstractButton>
#include <QElapsedTimer>
#include <QLineEdit>
#include <QPainterPath>
#include <QPixmap>
#include <QVariantAnimation>
#include <QWidget>

class Theme;

QPainterPath roundedPath(const QRectF& r, qreal tl, qreal tr, qreal br, qreal bl);

class IconButton : public QAbstractButton
{
    Q_OBJECT
public:
    IconButton(const QString& iconName, const QColor& normal, const QColor& active,
               const QString& tip = QString(), int iconSize = 18, QWidget* parent = nullptr);

    void setIconName(const QString& name);
    void setIconPixmap(const QPixmap& pm);
    void setColors(const QColor& normal, const QColor& active);
    void setIconSize(int size);
    void setButtonSize(int w, int h);
    void setDangerHover(bool enabled) { m_dangerHover = enabled; update(); }
    void setCornerRadius(qreal r) { m_radius = r; update(); }
    void setBgAlpha(int alpha) { m_bgAlpha = alpha; update(); }
    // < 0 — скрыть индикатор; 0..1 — тонкая полоса прогресса внизу кнопки.
    void setProgress(qreal p, const QColor& color = QColor());

    QSize sizeHint() const override { return m_size; }
    QSize minimumSizeHint() const override { return m_size; }

protected:
    void paintEvent(QPaintEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    void animateHover(qreal target);

    QString m_icon;
    bool m_hasCustomPixmap = false;
    QPixmap m_customPixmap;
    QColor m_normal;
    QColor m_active;
    int m_iconSize = 18;
    QSize m_size{ 32, 30 };
    qreal m_radius = 8.0;
    int m_bgAlpha = 0;
    qreal m_progress = -1.0;
    QColor m_progressColor;
    bool m_dangerHover = false;
    qreal m_hover = 0.0;
    QVariantAnimation* m_anim = nullptr;
};

class PanelWidget : public QWidget
{
    Q_OBJECT
public:
    explicit PanelWidget(Theme* theme, QWidget* parent = nullptr);

    void setCorners(qreal tl, qreal tr, qreal br, qreal bl);
    void setBorderEdges(bool top, bool bottom, bool left, bool right);
    void setUseSurfaceAlt(bool alt) { m_alt = alt; update(); }
    void setOverlayTint(const QColor& c) { m_tint = c; update(); }
    void setOpacity(qreal o) { m_opacity = qBound(0.0, o, 1.0); update(); }
    Theme* theme() const { return m_theme; }

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    Theme* m_theme = nullptr;
    qreal m_tl = 0, m_tr = 0, m_br = 0, m_bl = 0;
    bool m_top = false, m_bottom = false, m_left = false, m_right = false;
    bool m_alt = false;
    qreal m_opacity = 1.0;
    QColor m_tint;
};

class DragPanel : public QWidget
{
    Q_OBJECT
public:
    explicit DragPanel(QWidget* parent = nullptr);

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
};

/*
 * QLineEdit с плавным появлением только что набранных букв.
 * Анимация срабатывает только при обычном вводе с клавиатуры; вставка,
 * автодополнение, IME и программный setText остаются мгновенными.
 * Цвет текста должен задаваться палитрой (QPalette::Text), а не QSS.
 */
class TypingLineEdit : public QLineEdit
{
    Q_OBJECT
public:
    explicit TypingLineEdit(QWidget* parent = nullptr);

    void setTypingAnimationEnabled(bool enabled);
    bool typingAnimationEnabled() const { return m_enabled; }
    void setTypingStyle(const QString& style);

protected:
    void keyPressEvent(QKeyEvent* event) override;
    void inputMethodEvent(QInputMethodEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    void startAnimation(int start, int length);
    void finishAnimation();
    void onTick();

    bool m_enabled = true;
    bool m_animating = false;
    int m_animStart = 0;
    int m_animLen = 0;
    QElapsedTimer m_clock;
    QTimer* m_timer = nullptr;
    QPalette m_savedPalette;
    QColor m_textColor;
    QString m_style = QStringLiteral("rise");
};
