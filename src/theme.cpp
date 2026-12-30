#include "theme.h"
#include "settings.h"
#include "fonts.h"

#include <QStringList>
#include "i18n.h"

namespace {

QString rgbaCss(const QColor& c, double alpha)
{
    return QStringLiteral("rgba(%1, %2, %3, %4)")
        .arg(c.red()).arg(c.green()).arg(c.blue())
        .arg(QString::number(alpha, 'f', 3));
}

QString hexCss(const QColor& c)
{
    return c.name(QColor::HexRgb);
}

QColor mix(const QColor& a, const QColor& b, double t)
{
    return QColor::fromRgbF(a.redF() * (1 - t) + b.redF() * t,
                            a.greenF() * (1 - t) + b.greenF() * t,
                            a.blueF() * (1 - t) + b.blueF() * t);
}

} // namespace

Theme::Theme(Settings* settings, QObject* parent)
    : QObject(parent), m_settings(settings)
{
    reload();
}

QStringList Theme::presetIds()
{
    return { QStringLiteral("abyss"), QStringLiteral("midnight"), QStringLiteral("slate"),
             QStringLiteral("ocean"), QStringLiteral("carbon") };
}

QString Theme::presetTitle(const QString& id)
{
    if (id == QLatin1String("midnight")) return I18n::t(QStringLiteral("Полночь"));
    if (id == QLatin1String("slate")) return I18n::t(QStringLiteral("Графит"));
    if (id == QLatin1String("ocean")) return I18n::t(QStringLiteral("Океан"));
    if (id == QLatin1String("carbon")) return I18n::t(QStringLiteral("Уголь"));
    return I18n::t(QStringLiteral("Бездна"));
}

QString Theme::wallpaperFor(const QString& themeId)
{
    if (themeId == QLatin1String("midnight")) return QStringLiteral("mountains");
    if (themeId == QLatin1String("slate")) return QStringLiteral("forest");
    if (themeId == QLatin1String("ocean")) return QStringLiteral("ocean");
    if (themeId == QLatin1String("carbon")) return QStringLiteral("city");
    return QStringLiteral("aurora");
}

QStringList Theme::accentList()
{
    return { QStringLiteral("#4A658E"), QStringLiteral("#3E6273"), QStringLiteral("#5A617D"),
             QStringLiteral("#6C7480"), QStringLiteral("#7D6A4E"), QStringLiteral("#5F7157"),
             QStringLiteral("#7F5A56"),
             QStringLiteral("#476982"), QStringLiteral("#47706A"), QStringLiteral("#506D64"), QStringLiteral("#6A617E"), QStringLiteral("#765D69"), QStringLiteral("#825F51"), QStringLiteral("#78604F"), QStringLiteral("#555B68"), QStringLiteral("#394D69"), QStringLiteral("#625D70") };
}

QString Theme::accentTitle(const QString& hex)
{
    const QString h = hex.toUpper();
    if (h == QLatin1String("#4A658E")) return I18n::t(QStringLiteral("Сталь"));
    if (h == QLatin1String("#3E6273")) return I18n::t(QStringLiteral("Морская волна"));
    if (h == QLatin1String("#5A617D")) return I18n::t(QStringLiteral("Слива"));
    if (h == QLatin1String("#6C7480")) return I18n::t(QStringLiteral("Туман"));
    if (h == QLatin1String("#7D6A4E")) return I18n::t(QStringLiteral("Янтарь"));
    if (h == QLatin1String("#5F7157")) return I18n::t(QStringLiteral("Мох"));
    if (h == QLatin1String("#7F5A56")) return I18n::t(QStringLiteral("Терракота"));
    if (h == QLatin1String("#476982")) return I18n::t(QStringLiteral("Океан"));
    if (h == QLatin1String("#47706A")) return I18n::t(QStringLiteral("Изумрудный туман"));
    if (h == QLatin1String("#506D64")) return I18n::t(QStringLiteral("Мятный бриз"));
    if (h == QLatin1String("#6A617E")) return I18n::t(QStringLiteral("Лавандовая дымка"));
    if (h == QLatin1String("#765D69")) return I18n::t(QStringLiteral("Сахарная вата"));
    if (h == QLatin1String("#825F51")) return I18n::t(QStringLiteral("Персиковый рассвет"));
    if (h == QLatin1String("#78604F")) return I18n::t(QStringLiteral("Закатное сияние"));
    if (h == QLatin1String("#555B68")) return I18n::t(QStringLiteral("Графит"));
    if (h == QLatin1String("#394D69")) return I18n::t(QStringLiteral("Бездна"));
    if (h == QLatin1String("#625D70")) return I18n::t(QStringLiteral("Полночь"));
    return I18n::t(QStringLiteral("Акцент"));
}

void Theme::loadPreset(const QString& id, ThemeColors& c)
{
    if (id == QLatin1String("midnight")) {
        c.bgDeep = QColor("#0D0C0E"); c.bgBase = QColor("#141316");
        c.surface = QColor("#1C1B1F"); c.surfaceAlt = QColor("#26242A");
        c.text = QColor("#F0EFF1"); c.muted = QColor("#A2A0A6");
    } else if (id == QLatin1String("slate")) {
        c.bgDeep = QColor("#141417"); c.bgBase = QColor("#1B1A1D");
        c.surface = QColor("#242327"); c.surfaceAlt = QColor("#2E2D32");
        c.text = QColor("#F2F1F3"); c.muted = QColor("#A4A2A9");
    } else if (id == QLatin1String("ocean")) {
        c.bgDeep = QColor("#0D1416"); c.bgBase = QColor("#131B1E");
        c.surface = QColor("#1B2529"); c.surfaceAlt = QColor("#253338");
        c.text = QColor("#E9EEEF"); c.muted = QColor("#99A6A9");
    } else if (id == QLatin1String("carbon")) {
        c.bgDeep = QColor("#060607"); c.bgBase = QColor("#0B0B0C");
        c.surface = QColor("#141415"); c.surfaceAlt = QColor("#1E1E20");
        c.text = QColor("#EEEEEF"); c.muted = QColor("#9A9A9E");
    } else {
        c.bgDeep = QColor("#0B0E13"); c.bgBase = QColor("#101319");
        c.surface = QColor("#181B21"); c.surfaceAlt = QColor("#22262D");
        c.text = QColor("#ECEFF3"); c.muted = QColor("#9CA3AD");
    }
}

void Theme::reload()
{
    ThemeColors c;
    const QString themeId = m_settings ? m_settings->str(QStringLiteral("theme")) : QStringLiteral("abyss");
    loadPreset(themeId, c);
    const int opacity = m_settings ? m_settings->num(QStringLiteral("panelOpacity"), 68) : 68;
    QColor accent = QColor(m_settings ? m_settings->str(QStringLiteral("accent")) : QStringLiteral("#4A658E"));
    if (!accent.isValid()) accent = QColor("#4A658E");

    c.accent = accent;
    c.accentHover = mix(accent, QColor(255, 255, 255), 0.14);
    c.accentSoft = QColor(accent.red(), accent.green(), accent.blue(), 40);
    c.danger = QColor("#A65A5A");
    c.success = QColor("#5C876F");
    c.faint = QColor(c.muted.red(), c.muted.green(), c.muted.blue(), 150);

    const double a = qBound(55, opacity, 100) / 100.0;
    c.border = QColor(235, 235, 240, 30);
    c.surface = QColor(c.surface.red(), c.surface.green(), c.surface.blue(), int(a * 255));
    c.surfaceAlt = QColor(c.surfaceAlt.red(), c.surfaceAlt.green(), c.surfaceAlt.blue(),
                          int(qMin(1.0, a + 0.07) * 255));
    c.compact = m_settings ? m_settings->flag(QStringLiteral("compactMode")) : false;
    c.animations = m_settings ? m_settings->flag(QStringLiteral("animations")) : true;
    c.typingAnimation = m_settings ? m_settings->flag(QStringLiteral("typingAnimation")) : true;
    c.typingStyle = m_settings ? m_settings->str(QStringLiteral("typingStyle")) : QStringLiteral("rise");
    c.uiFont = Fonts::normalizeId(m_settings ? m_settings->str(QStringLiteral("uiFont")) : QStringLiteral("inter"));
    c.blur = m_settings ? m_settings->flag(QStringLiteral("blurEnabled")) : true;
    c.bgDeep.setAlpha(255);
    c.bgBase.setAlpha(255);

    m_c = c;
    emit changed();
}

QVariantMap Theme::toMap() const
{
    const int opacity = m_settings ? m_settings->num(QStringLiteral("panelOpacity"), 68) : 68;
    const double a = qBound(55, opacity, 100) / 100.0;
    QVariantMap m;
    m[QStringLiteral("id")] = m_settings ? m_settings->str(QStringLiteral("theme")) : QStringLiteral("abyss");
    m[QStringLiteral("bgDeep")] = hexCss(m_c.bgDeep);
    m[QStringLiteral("bgBase")] = hexCss(m_c.bgBase);
    m[QStringLiteral("surface")] = rgbaCss(m_c.surfaceAlt, qMin(0.82, a * 0.78));
    m[QStringLiteral("surfaceSolid")] = hexCss(m_c.surfaceAlt);
    m[QStringLiteral("surfaceAlt")] = rgbaCss(mix(m_c.surfaceAlt, QColor(255, 255, 255), 0.05), qMin(0.88, a * 0.85));
    m[QStringLiteral("text")] = hexCss(m_c.text);
    m[QStringLiteral("muted")] = hexCss(m_c.muted);
    m[QStringLiteral("faint")] = rgbaCss(m_c.muted, 0.55);
    m[QStringLiteral("border")] = rgbaCss(QColor(235, 235, 240), 0.10);
    m[QStringLiteral("borderStrong")] = rgbaCss(QColor(235, 235, 240), 0.18);
    m[QStringLiteral("accent")] = hexCss(m_c.accent);
    m[QStringLiteral("accentHover")] = hexCss(m_c.accentHover);
    m[QStringLiteral("accentSoft")] = rgbaCss(m_c.accent, 0.18);
    m[QStringLiteral("accentText")] = hexCss(mix(m_c.accent, QColor(255, 255, 255), 0.38));
    m[QStringLiteral("danger")] = hexCss(m_c.danger);
    m[QStringLiteral("dangerSoft")] = rgbaCss(m_c.danger, 0.16);
    m[QStringLiteral("success")] = hexCss(m_c.success);
    m[QStringLiteral("successSoft")] = rgbaCss(m_c.success, 0.16);
    m[QStringLiteral("animations")] = m_c.animations;
    m[QStringLiteral("typingAnimation")] = m_c.typingAnimation && m_c.animations;
    m[QStringLiteral("typingStyle")] = m_c.typingStyle;
    m[QStringLiteral("font")] = m_c.uiFont;
    return m;
}

QString Theme::qss() const
{
    const ThemeColors& c = m_c;
    const QString surfaceSolid = hexCss(mix(c.surfaceAlt, QColor(255, 255, 255), 0.015));
    const QString border = rgbaCss(QColor(235, 235, 240), 0.13);
    const QString text = hexCss(c.text);
    const QString muted = hexCss(c.muted);
    const QString accent = hexCss(c.accent);
    const QString accentHover = hexCss(c.accentHover);
    const QString accentSoft = rgbaCss(c.accent, 0.24);
    const QString danger = hexCss(c.danger);

    QString s;
    s += QStringLiteral("* { font-family: \"%1\"; }\n").arg(Fonts::family(c.uiFont));
    s += QStringLiteral(
        "QMenu { background-color: %1; color: %2; border: 1px solid %3; border-radius: 10px; padding: 6px; font-size: 13px; }\n"
        "QMenu::item { padding: 7px 26px 7px 14px; border-radius: 6px; margin: 1px 4px; background: transparent; }\n"
        "QMenu::item:selected { background-color: rgba(255, 255, 255, 0.08); color: %2; }\n"
        "QMenu::item:disabled { color: %5; }\n"
        "QMenu::separator { height: 1px; background: %3; margin: 5px 10px; }\n"
        "QMenu::icon { padding-left: 10px; }\n"
        "QMenu::indicator { width: 14px; height: 14px; margin-left: 8px; }\n"
        "QToolTip { background-color: %1; color: %2; border: 1px solid %3; border-radius: 6px; padding: 4px 8px; font-size: 12px; }\n"
        "QScrollBar:vertical { width: 10px; background: transparent; margin: 2px; }\n"
        "QScrollBar::handle:vertical { background: rgba(235, 235, 240, 0.18); border-radius: 4px; min-height: 26px; margin: 0 2px; }\n"
        "QScrollBar::handle:vertical:hover { background: rgba(235, 235, 240, 0.30); }\n"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }\n"
        "QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }\n"
        "QScrollBar:horizontal { height: 10px; background: transparent; margin: 2px; }\n"
        "QScrollBar::handle:horizontal { background: rgba(235, 235, 240, 0.18); border-radius: 4px; min-width: 26px; margin: 2px 0; }\n"
        "QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width: 0; }\n"
        "QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal { background: transparent; }\n"
        "QLineEdit#findEdit { background: transparent; border: none; font-size: 13px; padding: 0 4px; }\n"
        "QProgressBar#downloadProgress { background: rgba(235, 235, 240, 0.12); border: none; border-radius: 3px; }\n"
        "QProgressBar#downloadProgress::chunk { background: %6; border-radius: 3px; }\n"
        "QToolButton#bookmarkButton { background: transparent; border: none; border-radius: 7px; color: %2; padding: 4px 8px; font-size: 12px; }\n"
        "QToolButton#bookmarkButton:hover { background: rgba(255, 255, 255, 0.07); }\n"
        "QToolButton#bookmarkButton:pressed { background: rgba(255, 255, 255, 0.11); }\n"
        "QMessageBox, QDialog { background-color: %1; }\n"
        "QMessageBox QLabel, QDialog QLabel { color: %2; }\n"
        "QPushButton { background-color: rgba(255, 255, 255, 0.07); color: %2; border: 1px solid %3; border-radius: 7px; padding: 6px 16px; min-width: 72px; }\n"
        "QPushButton:hover { background-color: rgba(255, 255, 255, 0.12); }\n"
        "QPushButton:default { background-color: %6; border-color: %6; color: #FFFFFF; }\n"
        "QPushButton:default:hover { background-color: %7; border-color: %7; }\n"
        "QPushButton:focus { border-color: %6; }\n"
        "QCheckBox { color: %2; spacing: 8px; }\n"
        "QInputDialog QLineEdit { background: rgba(0, 0, 0, 0.30); color: %2; border: 1px solid %3; border-radius: 6px; padding: 5px 8px; }\n"
        "QWidget#downloadBar QLabel { color: %2; }\n"
    ).arg(surfaceSolid, text, border, accentSoft, muted, accent, accentHover);
    Q_UNUSED(danger);
    return s;
}
