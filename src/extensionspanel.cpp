#include "extensionspanel.h"
#include "appcore.h"
#include "extensionmanager.h"
#include "i18n.h"
#include "icons.h"
#include "theme.h"
#include "widgets.h"

#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QMouseEvent>
#include <QPixmap>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QTimer>
#include <QVBoxLayout>
#include <functional>

namespace {

class ClickableRow : public QFrame
{
public:
    explicit ClickableRow(QWidget* parent = nullptr) : QFrame(parent) {}
    std::function<void()> onClick;

protected:
    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && rect().contains(event->position().toPoint()) && onClick)
            onClick();
        QFrame::mouseReleaseEvent(event);
    }
};

QPixmap extensionIcon(const QVariantMap& e, const ThemeColors& c)
{
    const QString dataUrl = e.value(QStringLiteral("iconDataUrl")).toString();
    if (dataUrl.startsWith(QLatin1String("data:image/"))) {
        const int comma = dataUrl.indexOf(QLatin1Char(','));
        if (comma > 0) {
            const QByteArray bytes = QByteArray::fromBase64(dataUrl.mid(comma + 1).toLatin1());
            QPixmap pm;
            if (pm.loadFromData(bytes) && !pm.isNull())
                return pm.scaled(24, 24, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        }
    }
    const QIcon ic = Icons::icon(QStringLiteral("puzzle"), c.muted, c.text, 20);
    return ic.pixmap(24, 24);
}

QString smallButtonStyle(const ThemeColors& c)
{
    return QStringLiteral(
        "QPushButton { background: rgba(255,255,255,0.07); color: %1; border: 1px solid %2;"
        " border-radius: 7px; padding: 4px 9px; font-size: 11.5px; }"
        "QPushButton:hover { background: rgba(255,255,255,0.13); }")
        .arg(c.text.name(), c.border.name());
}

} // namespace

ExtensionsPanel::ExtensionsPanel(AppCore* core, QWidget* parent)
    : QWidget(parent), m_core(core)
{
    setWindowFlags(Qt::Popup | Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setFixedWidth(372);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    m_panel = new QFrame(this);
    m_panel->setObjectName(QStringLiteral("dtExtPanel"));
    root->addWidget(m_panel);
    auto* lay = new QVBoxLayout(m_panel);
    lay->setContentsMargins(12, 11, 12, 12);
    lay->setSpacing(8);

    const ThemeColors c = m_core && m_core->theme() ? m_core->theme()->colors() : ThemeColors{};
    m_panel->setStyleSheet(QStringLiteral(
        "QFrame#dtExtPanel { background: rgba(28,28,34,246); border: 1px solid rgba(235,235,240,0.17); border-radius: 15px; }"
        "QScrollArea { background: transparent; border: none; }"
        "QScrollArea > QWidget > QWidget { background: transparent; }")
        .arg(c.bgDeep.name()));

    auto* header = new QWidget(m_panel);
    auto* hl = new QHBoxLayout(header);
    hl->setContentsMargins(2, 0, 0, 0);
    hl->setSpacing(7);
    auto* logo = new QLabel(header);
    logo->setPixmap(Icons::icon(QStringLiteral("puzzle"), c.muted, c.text, 18).pixmap(18, 18));
    logo->setStyleSheet(QStringLiteral("background: transparent;"));
    auto* title = new QLabel(I18n::t(QStringLiteral("Расширения")), header);
    title->setStyleSheet(QStringLiteral("color: %1; font-size: 14px; font-weight: 600; background: transparent;").arg(c.text.name()));
    hl->addWidget(logo);
    hl->addWidget(title, 1);
    auto* gear = new IconButton(QStringLiteral("settings"), c.muted, c.text,
                                I18n::t(QStringLiteral("Управление расширениями")), 16, header);
    gear->setButtonSize(28, 28);
    connect(gear, &QAbstractButton::clicked, this, [this]() {
        hide();
        emit manageRequested();
    });
    hl->addWidget(gear);
    lay->addWidget(header);

    auto* sep = new QFrame(m_panel);
    sep->setFixedHeight(1);
    sep->setStyleSheet(QStringLiteral("background: %1; border: none;").arg(c.border.name()));
    lay->addWidget(sep);

    m_scroll = new QScrollArea(m_panel);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setWidgetResizable(true);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->setMaximumHeight(380);
    m_scroll->setStyleSheet(QStringLiteral("QScrollArea { background: transparent; border: none; }"));
    m_scroll->viewport()->setStyleSheet(QStringLiteral("background: transparent;"));
    m_list = new QWidget(m_scroll);
    m_listLayout = new QVBoxLayout(m_list);
    m_listLayout->setContentsMargins(0, 2, 0, 2);
    m_listLayout->setSpacing(2);
    m_scroll->setWidget(m_list);
    lay->addWidget(m_scroll);

    m_empty = new QLabel(I18n::t(QStringLiteral("Нет установленных расширений")), m_panel);
    m_empty->setAlignment(Qt::AlignCenter);
    m_empty->setWordWrap(true);
    m_empty->setStyleSheet(QStringLiteral("color: %1; font-size: 12px; padding: 18px 10px; background: transparent;").arg(c.muted.name()));
    m_empty->hide();
    lay->addWidget(m_empty);

    auto* footer = new QWidget(m_panel);
    auto* fl = new QHBoxLayout(footer);
    fl->setContentsMargins(0, 4, 0, 0);
    fl->setSpacing(7);
    auto* installBtn = new QPushButton(I18n::t(QStringLiteral("Установить из файла…")), footer);
    installBtn->setCursor(Qt::PointingHandCursor);
    installBtn->setStyleSheet(smallButtonStyle(c));
    connect(installBtn, &QPushButton::clicked, this, [this]() {
        hide();
        emit installFileRequested();
    });
    auto* manageBtn = new QPushButton(I18n::t(QStringLiteral("Управление расширениями")), footer);
    manageBtn->setCursor(Qt::PointingHandCursor);
    manageBtn->setStyleSheet(smallButtonStyle(c));
    connect(manageBtn, &QPushButton::clicked, this, [this]() {
        hide();
        emit manageRequested();
    });
    fl->addWidget(installBtn);
    fl->addStretch(1);
    fl->addWidget(manageBtn);
    lay->addWidget(footer);
}

void ExtensionsPanel::refresh()
{
    if (!m_listLayout || !m_core || !m_core->extensions()) return;
    while (QLayoutItem* item = m_listLayout->takeAt(0)) {
        if (item->widget()) item->widget()->deleteLater();
        delete item;
    }
    const ThemeColors c = m_core->theme() ? m_core->theme()->colors() : ThemeColors{};
    const QVariantList list = m_core->extensions()->list();
    bool any = false;
    for (const QVariant& v : list) {
        const QVariantMap e = v.toMap();
        const QString id = e.value(QStringLiteral("id")).toString();
        if (id.isEmpty()) continue;
        if (e.value(QStringLiteral("builtIn")).toBool()) continue;
        any = true;
        const bool enabled = e.value(QStringLiteral("enabled")).toBool();
        const QString name = e.value(QStringLiteral("name")).toString();
        const QString version = e.value(QStringLiteral("version")).toString();
        const QString popupPath = e.value(QStringLiteral("popupPath")).toString();
        const QString optionsPath = e.value(QStringLiteral("optionsPath")).toString();
        const QString title = e.value(QStringLiteral("actionTitle")).toString().isEmpty()
            ? name : e.value(QStringLiteral("actionTitle")).toString();
        const bool hasAction = enabled && (!popupPath.isEmpty() || !optionsPath.isEmpty());
        const QString actionPage = !popupPath.isEmpty() ? popupPath : optionsPath;
        const bool actionIsOptions = popupPath.isEmpty() && !optionsPath.isEmpty();

        auto* row = new ClickableRow(m_list);
        row->setObjectName(QStringLiteral("dtExtRow"));
        row->setAttribute(Qt::WA_Hover, true);
        row->setStyleSheet(QStringLiteral(
            "QFrame#dtExtRow { background: transparent; border-radius: 9px; }"
            "QFrame#dtExtRow:hover { background: rgba(255,255,255,0.07); }"));
        auto* rl = new QHBoxLayout(row);
        rl->setContentsMargins(6, 7, 4, 7);
        rl->setSpacing(10);

        auto* iconLbl = new QLabel(row);
        iconLbl->setFixedSize(28, 28);
        iconLbl->setAlignment(Qt::AlignCenter);
        iconLbl->setPixmap(extensionIcon(e, c));
        iconLbl->setStyleSheet(QStringLiteral("background: transparent;"));
        rl->addWidget(iconLbl);

        auto* textCol = new QVBoxLayout();
        textCol->setContentsMargins(0, 0, 0, 0);
        textCol->setSpacing(1);
        auto* nameLbl = new QLabel(name + (version.isEmpty() ? QString() : QStringLiteral(" · ") + version), row);
        nameLbl->setStyleSheet(QStringLiteral("color: %1; font-size: 12.5px; font-weight: 600; background: transparent;").arg(enabled ? c.text.name() : c.muted.name()));
        auto* statusLbl = new QLabel(row);
        QString status;
        if (!enabled) status = I18n::t(QStringLiteral("Выключено"));
        else if (!popupPath.isEmpty() || !optionsPath.isEmpty()) status = I18n::t(QStringLiteral("Открыть"));
        else if (e.value(QStringLiteral("hasContentScripts")).toBool()) status = I18n::t(QStringLiteral("Работает на сайтах"));
        else status = I18n::t(QStringLiteral("Нет активного действия"));
        statusLbl->setText(status);
        statusLbl->setStyleSheet(QStringLiteral("color: %1; font-size: 11px; background: transparent;").arg(c.muted.name()));
        textCol->addWidget(nameLbl);
        textCol->addWidget(statusLbl);
        rl->addLayout(textCol, 1);

        const QStringList unsupported = e.value(QStringLiteral("unsupported")).toStringList();
        if (!unsupported.isEmpty()) {
            const QString tip = I18n::t(QStringLiteral("Не поддерживается: ")) + unsupported.join(QStringLiteral(", "));
            row->setToolTip(tip);
            nameLbl->setToolTip(tip);
        }

        auto* pin = new IconButton(QStringLiteral("pin"), c.muted, c.text,
                                   e.value(QStringLiteral("pinned")).toBool()
                                       ? I18n::t(QStringLiteral("Открепить")) : I18n::t(QStringLiteral("Закрепить")),
                                   15, row);
        pin->setCheckable(true);
        pin->setChecked(e.value(QStringLiteral("pinned")).toBool());
        pin->setButtonSize(26, 26);
        connect(pin, &QAbstractButton::toggled, this, [this, id](bool on) {
            QTimer::singleShot(0, this, [this, id, on]() {
                if (m_core && m_core->extensions()) m_core->extensions()->setPinned(id, on);
            });
        });
        rl->addWidget(pin);

        if (hasAction) {
            if (!popupPath.isEmpty() && !optionsPath.isEmpty()) {
                auto* opts = new IconButton(QStringLiteral("settings"), c.muted, c.text,
                                            I18n::t(QStringLiteral("Настройки")), 15, row);
                opts->setButtonSize(26, 26);
                connect(opts, &QAbstractButton::clicked, this, [this, id, optionsPath, title]() {
                    hide();
                    emit extensionActionRequested(id, optionsPath, title, true);
                });
                rl->addWidget(opts);
            }
            auto* openBtn = new QPushButton(actionIsOptions ? I18n::t(QStringLiteral("Настройки"))
                                                             : I18n::t(QStringLiteral("Открыть")), row);
            openBtn->setCursor(Qt::PointingHandCursor);
            openBtn->setStyleSheet(smallButtonStyle(c));
            connect(openBtn, &QPushButton::clicked, this, [this, id, actionPage, title, actionIsOptions]() {
                hide();
                emit extensionActionRequested(id, actionPage, title, actionIsOptions);
            });
            rl->addWidget(openBtn);
            row->setCursor(Qt::PointingHandCursor);
            row->onClick = [this, id, actionPage, title, actionIsOptions]() {
                hide();
                emit extensionActionRequested(id, actionPage, title, actionIsOptions);
            };
        } else {
            row->setCursor(Qt::ArrowCursor);
        }
        m_listLayout->addWidget(row);
    }
    m_scroll->setVisible(any);
    m_empty->setVisible(!any);
    if (any) m_listLayout->addStretch(1);
    adjustSize();
}

void ExtensionsPanel::popupAt(QWidget* anchor)
{
    m_anchor = anchor;
    refresh();
    QWidget* owner = anchor ? anchor->window() : nullptr;
    QPoint pos = anchor ? anchor->mapToGlobal(QPoint(anchor->width() / 2 - width() / 2, anchor->height() + 8))
                        : QCursor::pos();
    QScreen* screen = QGuiApplication::screenAt(pos);
    if (!screen) screen = QGuiApplication::primaryScreen();
    QRect avail = screen ? screen->availableGeometry() : QRect(0, 0, 1920, 1080);
    if (owner && owner->isVisible()) {
        const QRect ownerRect(owner->mapToGlobal(QPoint(0, 0)), owner->size());
        const QRect allowed = ownerRect.adjusted(8, 8, -8, -8);
        if (allowed.width() >= 240 && allowed.height() >= 140)
            avail = avail.intersected(allowed);
    }
    adjustSize();
    const int maxHeight = qMax(160, qMin(520, avail.height()));
    const int h = qMin(sizeHint().height(), maxHeight);
    resize(width(), h);
    if (anchor) {
        const QPoint tl = anchor->mapToGlobal(QPoint(0, 0));
        pos = QPoint(tl.x() + (anchor->width() - width()) / 2, tl.y() + anchor->height() + 8);
        if (pos.y() + height() > avail.bottom() + 1)
            pos.setY(tl.y() - height() - 8);
    }
    const int maxX = qMax(avail.left(), avail.right() - width() + 1);
    const int maxY = qMax(avail.top(), avail.bottom() - height() + 1);
    pos.setX(qBound(avail.left(), pos.x(), maxX));
    pos.setY(qBound(avail.top(), pos.y(), maxY));
    move(pos);
    show();
    raise();
    activateWindow();
}
