#include "splashoverlay.h"
#include "theme.h"

#include <QFontMetricsF>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QLinearGradient>
#include <QPainterPath>
#include <QRadialGradient>
#include <QTime>
#include <cmath>
#include "i18n.h"

namespace {

constexpr double kTotalMs = 2920.0;
constexpr double kOutroStartMs = 2340.0;
constexpr double kStaticHoldMs = 1150.0;

double clamp01(double v) { return v < 0.0 ? 0.0 : (v > 1.0 ? 1.0 : v); }
double easeOutCubic(double t) { t = clamp01(t); const double u = 1.0 - t; return 1.0 - u * u * u; }
double easeInOutCubic(double t)
{
    t = clamp01(t);
    return t < 0.5 ? 4.0 * t * t * t : 1.0 - std::pow(-2.0 * t + 2.0, 3.0) / 2.0;
}

} // namespace


struct SplashMood {
    QColor c1;
    QColor c2;
    QColor glow;
    QColor glyph;
    QString subtitle;
    int kind; // 0 утро, 1 день, 2 вечер, 3 ночь
};

SplashMood moodForHour(int hour)
{
    if (hour >= 5 && hour < 12) {
        return { QColor(214, 150, 112), QColor(126, 140, 188), QColor(255, 186, 128),
                 QColor(255, 224, 178), I18n::t(QStringLiteral("Тихое утро — начнём день без лишнего шума")), 0 };
    }
    if (hour >= 12 && hour < 18) {
        return { QColor(96, 148, 196), QColor(88, 166, 178), QColor(150, 206, 238),
                 QColor(255, 236, 190), I18n::t(QStringLiteral("Спокойный день — всё важное под рукой")), 1 };
    }
    if (hour >= 18 && hour < 23) {
        return { QColor(142, 92, 164), QColor(200, 122, 96), QColor(232, 150, 128),
                 QColor(255, 202, 168), I18n::t(QStringLiteral("Добрый вечер — время замедлиться и выдохнуть")), 2 };
    }
    return { QColor(62, 76, 148), QColor(96, 74, 156), QColor(118, 138, 224),
             QColor(243, 232, 204), I18n::t(QStringLiteral("Тихая ночь — спокойного серфинга без лишнего шума")), 3 };
}

void drawTimeGlyph(QPainter& p, int kind, const QPointF& c, double r, double time,
                   const QColor& color, double alpha)
{
    if (alpha <= 0.002) return;
    p.save();
    p.setOpacity(p.opacity() * clamp01(alpha));
    QColor col = color;
    QPen pen(col, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    if (kind == 3) {
        // Полумесяц: вычитаем смещённый круг.
        QPainterPath moon;
        moon.addEllipse(QRectF(c.x() - r, c.y() - r, r * 2.0, r * 2.0));
        QPainterPath cut;
        cut.addEllipse(QRectF(c.x() - r * 0.45, c.y() - r * 1.08, r * 1.9, r * 1.9));
        p.fillPath(moon.subtracted(cut), col);
        p.setPen(Qt::NoPen);
        p.setBrush(col);
        p.drawEllipse(QPointF(c.x() + r * 0.92, c.y() - r * 0.7), 1.3, 1.3);
        p.drawEllipse(QPointF(c.x() + r * 0.42, c.y() + r * 0.82), 1.0, 1.0);
    } else {
        const double sunR = r * 0.48;
        QPointF sc = c;
        if (kind == 0) sc.setY(c.y() - r * 0.05);
        if (kind == 2) sc.setY(c.y() - r * 0.10);
        p.setBrush(col);
        if (kind == 0 || kind == 2) {
            // Восход/закат: солнце наполовину над линией горизонта.
            p.save();
            QPainterPath clip;
            clip.addRect(QRectF(c.x() - r * 1.4, c.y() - r * 1.4, r * 2.8, r * 1.4 + r * 0.25));
            p.setClipPath(clip);
            p.setPen(Qt::NoPen);
            p.drawEllipse(sc, sunR, sunR);
            p.restore();
            p.setPen(QPen(col, 1.7, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(QPointF(c.x() - r * 1.05, c.y() + r * 0.28), QPointF(c.x() + r * 1.05, c.y() + r * 0.28));
            // Лучики по дуге над горизонтом.
            p.setPen(QPen(col, 1.6, Qt::SolidLine, Qt::RoundCap));
            for (int i = 0; i < 5; ++i) {
                const double a = -M_PI * 1.04 + i * (M_PI * 1.08 / 4.0);
                const QPointF d(std::cos(a), std::sin(a));
                p.drawLine(sc + d * (sunR + 2.4), sc + d * (sunR + 5.2));
            }
        } else {
            p.setPen(Qt::NoPen);
            p.drawEllipse(sc, sunR, sunR);
            p.setPen(QPen(col, 1.6, Qt::SolidLine, Qt::RoundCap));
            const double rot = time * 0.45;
            for (int i = 0; i < 8; ++i) {
                const double a = rot + i * M_PI / 4.0;
                const QPointF d(std::cos(a), std::sin(a));
                p.drawLine(sc + d * (sunR + 2.0), sc + d * (sunR + 5.0));
            }
        }
    }
    p.restore();
}

double mixc(double a, double b, double t) { return a + (b - a) * t; }

SplashOverlay::SplashOverlay(Theme* theme, const QString& logoPath, QWidget* parent)
    : QWidget(parent), m_theme(theme)
{
    setAttribute(Qt::WA_TranslucentBackground, true);
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::PointingHandCursor);
    if (!logoPath.isEmpty()) {
        m_logo = QPixmap(logoPath);
    }
    m_animations = m_theme ? m_theme->animations() : true;
    m_timer = new QTimer(this);
    m_timer->setTimerType(Qt::PreciseTimer);
    m_timer->setInterval(16);
    connect(m_timer, &QTimer::timeout, this, &SplashOverlay::tick);
    hide();
}

QString SplashOverlay::greetingForHour(int hour)
{
    if (hour >= 5 && hour < 12) return I18n::t(QStringLiteral("Доброе утро"));
    if (hour >= 12 && hour < 18) return I18n::t(QStringLiteral("Добрый день"));
    if (hour >= 18 && hour < 23) return I18n::t(QStringLiteral("Добрый вечер"));
    return I18n::t(QStringLiteral("Доброй ночи"));
}

void SplashOverlay::start()
{
    m_finished = false;
    m_t = 0.0;
    m_staticElapsed = 0.0;
    m_animations = m_theme ? m_theme->animations() : true;
    m_clock.restart();
    m_timer->start();
    show();
    raise();
    setFocus(Qt::OtherFocusReason);
    update();
}

void SplashOverlay::skip()
{
    if (m_finished) return;
    if (!m_animations) {
        finishNow();
        return;
    }
    if (m_t < kOutroStartMs) {
        m_t = kOutroStartMs;
        update();
    }
}

void SplashOverlay::tick()
{
    const qint64 dt = m_clock.restart();
    if (m_animations) {
        m_t += double(dt);
        if (m_t >= kTotalMs) {
            finishNow();
            return;
        }
    } else {
        m_staticElapsed += double(dt);
        if (m_staticElapsed >= kStaticHoldMs) {
            finishNow();
            return;
        }
    }
    update();
}

void SplashOverlay::finishNow()
{
    if (m_finished) return;
    m_finished = true;
    m_timer->stop();
    hide();
    emit finished();
}

void SplashOverlay::mousePressEvent(QMouseEvent* event)
{
    Q_UNUSED(event);
    skip();
}

void SplashOverlay::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape || event->key() == Qt::Key_Return
        || event->key() == Qt::Key_Enter || event->key() == Qt::Key_Space) {
        skip();
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}

void SplashOverlay::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);
    if (!m_theme) return;
    const ThemeColors c = m_theme->colors();
    const int hour = QTime::currentTime().hour();
    const SplashMood mood = moodForHour(hour);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);

    const QRectF r = QRectF(rect());
    QPainterPath clip;
    clip.addRoundedRect(r, 16, 16);
    p.setClipPath(clip);

    double logoP = 1.0, greetP = 1.0, master = 1.0, bgA = 1.0;
    if (m_animations) {
        const double t = m_t;
        const double outro = easeInOutCubic((t - kOutroStartMs) / (kTotalMs - kOutroStartMs));
        master = 1.0 - outro;
        bgA = easeOutCubic(t / 240.0) * master;
        logoP = easeOutCubic((t - 110.0) / 760.0);
        greetP = easeOutCubic((t - 560.0) / 760.0);
    }
    const double time = m_animations ? m_t / 1000.0 : 0.8;

    // 1. Глубокий фон в тон теме с мягким цветом времени суток.
    QColor top = c.bgDeep;
    top = QColor(int(mixc(top.red(), mood.c1.red(), 0.34)),
                 int(mixc(top.green(), mood.c1.green(), 0.34)),
                 int(mixc(top.blue(), mood.c1.blue(), 0.34)));
    QColor bottom = c.bgDeep;
    bottom = QColor(int(mixc(bottom.red(), mood.c2.red(), 0.16)),
                    int(mixc(bottom.green(), mood.c2.green(), 0.16)),
                    int(mixc(bottom.blue(), mood.c2.blue(), 0.16)));
    QLinearGradient bg(QPointF(r.left(), r.top()), QPointF(r.left(), r.bottom()));
    QColor tc = top; tc.setAlphaF(float(clamp01(bgA)));
    QColor bc = bottom; bc.setAlphaF(float(clamp01(bgA)));
    bg.setColorAt(0.0, tc);
    bg.setColorAt(1.0, bc);
    p.fillPath(clip, bg);

    if (master <= 0.002) return;

    p.save();
    p.setOpacity(float(clamp01(master)));

    // 2. Живые цветные пятна-облака, медленно дрейфующие на фоне.
    struct Blob { double x, y, rad; QColor col; double speed; double phase; };
    QColor b1 = mood.c1, b2 = mood.c2, b3 = mood.glow;
    const Blob blobs[3] = {
        { 0.24, 0.30, 0.46, b1, 0.23, 0.0 },
        { 0.78, 0.36, 0.42, b2, 0.19, 2.1 },
        { 0.52, 0.72, 0.50, b3, 0.15, 4.2 }
    };
    p.setPen(Qt::NoPen);
    for (int i = 0; i < 3; ++i) {
        const double bx = r.width() * (blobs[i].x + 0.045 * std::sin(time * blobs[i].speed + blobs[i].phase));
        const double by = r.height() * (blobs[i].y + 0.05 * std::cos(time * blobs[i].speed * 0.8 + blobs[i].phase));
        const double rad = r.width() * blobs[i].rad;
        QRadialGradient g(QPointF(bx, by), rad);
        QColor col = blobs[i].col;
        col.setAlphaF(float(0.22 * bgA));
        QColor col0 = col; col0.setAlphaF(0.0);
        g.setColorAt(0.0, col);
        g.setColorAt(1.0, col0);
        p.setBrush(g);
        p.drawEllipse(QPointF(bx, by), rad, rad);
    }

    // 3. Звёзды/пылинки: ночью и вечером мерцают, утром и днём медленно плывут.
    const int particleCount = (mood.kind >= 2) ? 64 : 34;
    for (int i = 0; i < particleCount; ++i) {
        const double seed = double(i + 1) * 12.9898;
        double px = std::fmod(std::sin(seed) * 43758.5453, 1.0);
        if (px < 0) px += 1.0;
        double py = std::fmod(std::sin(seed * 1.73 + 2.1) * 24634.6345, 1.0);
        if (py < 0) py += 1.0;
        const double drift = (mood.kind >= 2) ? 0.0028 : 0.0055;
        py = std::fmod(py - time * drift * (0.5 + (i % 5) * 0.28), 1.0);
        if (py < 0) py += 1.0;
        const double x = px * r.width();
        const double y = py * r.height() * 0.82;
        const double twinkle = 0.35 + 0.65 * (0.5 + 0.5 * std::sin(time * (0.7 + (i % 4) * 0.33) + i * 1.9));
        const double baseA = (mood.kind >= 2) ? 0.55 : 0.30;
        const double size = (mood.kind >= 2 ? 0.7 : 0.5) + (i % 3) * 0.45;
        QColor pc = (mood.kind >= 2) ? QColor(255, 246, 224) : mood.glyph;
        pc.setAlphaF(float(clamp01(baseA * twinkle * bgA * (0.55 + 0.45 * logoP))));
        p.setPen(Qt::NoPen);
        p.setBrush(pc);
        p.drawEllipse(QPointF(x, y), size, size);
    }

    // 4. Тёплое свечение у горизонта и слоистые холмы внизу.
    const double horizonY = r.height() * 0.73;
    QRadialGradient horizon(QPointF(r.center().x(), horizonY), r.width() * 0.60);
    QColor hc = mood.glow; hc.setAlphaF(float(0.20 * bgA));
    QColor hc0 = hc; hc0.setAlphaF(0.0);
    horizon.setColorAt(0.0, hc);
    horizon.setColorAt(1.0, hc0);
    p.setPen(Qt::NoPen);
    p.setBrush(horizon);
    p.drawEllipse(QPointF(r.center().x(), horizonY), r.width() * 0.60, r.height() * 0.22);

    for (int layer = 2; layer >= 0; --layer) {
        QPainterPath hill;
        const double baseY = r.height() * (0.74 + layer * 0.075);
        const double amp = 14.0 + layer * 10.0;
        const double phase = time * (0.22 + layer * 0.05) + layer * 1.6;
        hill.moveTo(r.left(), r.bottom());
        hill.lineTo(r.left(), baseY);
        const int steps = 32;
        for (int i = 0; i <= steps; ++i) {
            const double fx = double(i) / steps;
            const double y = baseY + std::sin(fx * M_PI * (1.4 + layer * 0.55) + phase) * amp
                             + std::sin(fx * M_PI * 3.1 - phase * 0.7) * (amp * 0.35);
            hill.lineTo(r.left() + fx * r.width(), y);
        }
        hill.lineTo(r.right(), r.bottom());
        hill.closeSubpath();
        QColor hillCol = c.bgDeep;
        QColor tint = (layer % 2 == 0) ? mood.c1 : mood.c2;
        hillCol = QColor(int(mixc(hillCol.red(), tint.red(), 0.18 + layer * 0.05)),
                         int(mixc(hillCol.green(), tint.green(), 0.18 + layer * 0.05)),
                         int(mixc(hillCol.blue(), tint.blue(), 0.18 + layer * 0.05)),
                         int(235 - layer * 26));
        hillCol.setAlphaF(float(clamp01((0.82 - layer * 0.12) * bgA)));
        p.fillPath(hill, hillCol);
    }

    // 5. Центральная композиция: сияние, стеклянная плитка с логотипом, приветствие.
    const QPointF center(r.center().x(), r.center().y() - 34.0);
    const double haloPulse = 1.0 + 0.05 * std::sin(time * 1.35);

    if (logoP > 0.002) {
        const double haloR = 240.0 * haloPulse * (0.86 + 0.14 * logoP);
        QRadialGradient halo(center, haloR);
        QColor halo1 = mood.glow;
        halo1.setAlphaF(float(0.22 * logoP));
        QColor halo2 = mood.glow; halo2.setAlphaF(0.0);
        QColor haloMid = mood.glow; haloMid.setAlphaF(float(0.075 * logoP));
        halo.setColorAt(0.0, halo1);
        halo.setColorAt(0.45, haloMid);
        halo.setColorAt(1.0, halo2);
        p.setBrush(halo);
        p.setPen(Qt::NoPen);
        p.drawEllipse(center, haloR, haloR);

        // Тонкое вращающееся кольцо-орбита вокруг плитки.
        p.save();
        p.setOpacity(p.opacity() * float(clamp01(logoP)));
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(255, 255, 255, 28), 1.0));
        p.drawEllipse(center, 86.0, 86.0);
        p.setPen(QPen(mood.glow, 2.0, Qt::SolidLine, Qt::RoundCap));
        const double orbit = time * 0.65;
        p.drawArc(QRectF(center.x() - 86.0, center.y() - 86.0, 172.0, 172.0),
                  int((-orbit * 180.0 / M_PI) * 16.0), 30 * 16);
        for (int i = 0; i < 2; ++i) {
            const double a = orbit + i * M_PI;
            const QPointF dot(center.x() + std::cos(a) * 86.0, center.y() + std::sin(a) * 86.0);
            QColor dc = mood.glow; dc.setAlphaF(0.85f);
            p.setPen(Qt::NoPen);
            p.setBrush(dc);
            p.drawEllipse(dot, 2.2, 2.2);
        }
        p.restore();

        // Стеклянная плитка (squircle) с логотипом.
        const double sc = 0.82 + 0.18 * logoP;
        const double floatY = std::sin(time * 1.25) * 3.0;
        const double side = 120.0;
        p.save();
        p.setOpacity(p.opacity() * float(clamp01(logoP)));
        p.translate(center.x(), center.y() + 12.0 * (1.0 - logoP) + floatY);
        p.scale(sc, sc);
        const QRectF tile(-side / 2.0, -side / 2.0, side, side);
        QPainterPath tilePath;
        tilePath.addRoundedRect(tile, 32.0, 32.0);
        // Мягкая тень под плиткой.
        QRadialGradient sh(QPointF(0, side * 0.46), side * 0.72);
        sh.setColorAt(0.0, QColor(0, 0, 0, 120));
        sh.setColorAt(1.0, QColor(0, 0, 0, 0));
        p.setPen(Qt::NoPen);
        p.setBrush(sh);
        p.drawEllipse(QPointF(0, side * 0.38), side * 0.72, side * 0.28);

        QLinearGradient tileBg(QPointF(-side / 2.0, -side / 2.0), QPointF(side / 2.0, side / 2.0));
        tileBg.setColorAt(0.0, QColor(255, 255, 255, 44));
        tileBg.setColorAt(0.45, QColor(255, 255, 255, 18));
        tileBg.setColorAt(1.0, QColor(255, 255, 255, 8));
        p.setBrush(tileBg);
        p.setPen(QPen(QColor(255, 255, 255, 48), 1.0));
        p.drawPath(tilePath);
        // Верхний блик.
        QLinearGradient sheen(QPointF(0, -side / 2.0), QPointF(0, 0));
        sheen.setColorAt(0.0, QColor(255, 255, 255, 38));
        sheen.setColorAt(1.0, QColor(255, 255, 255, 0));
        p.setPen(Qt::NoPen);
        p.setBrush(sheen);
        p.save();
        p.setClipPath(tilePath);
        p.drawEllipse(QPointF(0, -side * 0.44), side * 0.52, side * 0.28);
        p.restore();

        if (!m_logo.isNull()) {
            const double logoSize = 84.0;
            const QRectF logoRect(-logoSize / 2.0, -logoSize / 2.0, logoSize, logoSize);
            p.setOpacity(p.opacity() * float(clamp01((logoP - 0.15) / 0.85)));
            p.drawPixmap(logoRect, m_logo, QRectF(m_logo.rect()));
        }
        p.restore();
    }

    // 6. Приветствие с иконкой времени суток, подпись и нижняя строка.
    if (greetP > 0.002) {
        const double yLift = 12.0 * (1.0 - greetP);
        const double greetY = center.y() + 96.0 + yLift;
        const QString greet = greetingForHour(hour);
        QFont gf = font();
        gf.setPixelSize(30);
        gf.setWeight(QFont::DemiBold);
        gf.setLetterSpacing(QFont::AbsoluteSpacing, 0.15);
        p.setFont(gf);
        const QFontMetricsF gfm(gf);
        const double tw = gfm.horizontalAdvance(greet);
        const double glyphSize = 30.0;
        const double gap = 12.0;
        const double startX = r.center().x() - (tw + glyphSize + gap) / 2.0;
        p.save();
        p.setOpacity(p.opacity() * float(clamp01(greetP)));
        // Лёгкая тень под текстом для глубины.
        QColor shadow(0, 0, 0, 90);
        p.setPen(shadow);
        p.drawText(QRectF(startX + glyphSize + gap, greetY + 2.0, tw + 8.0, 44.0),
                   Qt::AlignLeft | Qt::AlignVCenter, greet);
        p.setPen(c.text);
        p.drawText(QRectF(startX + glyphSize + gap, greetY, tw + 8.0, 44.0),
                   Qt::AlignLeft | Qt::AlignVCenter, greet);

        // Иконка времени суток в маленькой стеклянной плашке.
        const QPointF gc(startX + glyphSize / 2.0, greetY + 21.0);
        p.setPen(QPen(QColor(255, 255, 255, 34), 1.0));
        p.setBrush(QColor(255, 255, 255, 14));
        p.drawEllipse(gc, glyphSize / 2.0, glyphSize / 2.0);
        drawTimeGlyph(p, mood.kind, gc, 9.5, time, mood.glyph, 0.95);

        QFont sf = font();
        sf.setPixelSize(12.5);
        sf.setWeight(QFont::Medium);
        sf.setLetterSpacing(QFont::AbsoluteSpacing, 0.08);
        p.setFont(sf);
        QColor subCol = c.muted;
        subCol.setAlphaF(float(clamp01(greetP * 0.95)));
        p.setPen(subCol);
        p.drawText(QRectF(r.left() + 30.0, greetY + 44.0 + yLift * 0.3, r.width() - 60.0, 24.0),
                   Qt::AlignHCenter | Qt::AlignVCenter, mood.subtitle);
        p.restore();
    }

    // 7. Нижняя подпись и тонкая полоса прогресса заставки.
    if (greetP > 0.002) {
        p.save();
        p.setOpacity(p.opacity() * float(clamp01(greetP * 0.9)));
        QFont bf = font();
        bf.setPixelSize(11);
        bf.setWeight(QFont::Medium);
        bf.setLetterSpacing(QFont::AbsoluteSpacing, 0.16);
        p.setFont(bf);
        QColor bc = c.muted;
        p.setPen(bc);
        p.drawText(QRectF(r.left(), r.bottom() - 64.0, r.width(), 20.0),
                   Qt::AlignHCenter | Qt::AlignVCenter, QStringLiteral("DEEPTIZ BROWSER"));
        const double pw = 132.0;
        const QRectF track(r.center().x() - pw / 2.0, r.bottom() - 38.0, pw, 2.5);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, 22));
        p.drawRoundedRect(track, 1.25, 1.25);
        const double frac = m_animations ? clamp01((m_t - 180.0) / (kOutroStartMs - 180.0)) : 1.0;
        if (frac > 0.005) {
            QColor acc = mood.glow;
            acc.setAlphaF(0.85f);
            p.setBrush(acc);
            p.drawRoundedRect(QRectF(track.left(), track.top(), pw * frac, track.height()), 1.25, 1.25);
        }
        p.restore();
    }

    p.restore();
}
