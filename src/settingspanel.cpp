#include "internaldocument.h"
#include "settingspanel.h"
#include "passwordsettings.h"
#include "appcore.h"
#include "bridge.h"
#include "browsercontext.h"
#include "browserwindow.h"
#include "i18n.h"
#include "icons.h"
#include "settings.h"
#include "theme.h"
#include "widgets.h"

#include <QHBoxLayout>
#include <QHideEvent>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPropertyAnimation>
#include <QRegion>
#include <QResizeEvent>
#include <QUrl>
#include <QVBoxLayout>
#include <QWebChannel>
#include <QWebEnginePage>
#include <QWebEngineProfile>
#include <QWebEngineView>
#include "i18n.h"

namespace {

class SettingsWebPage : public QWebEnginePage
{
public:
    using QWebEnginePage::QWebEnginePage;

protected:
    bool acceptNavigationRequest(const QUrl& url, NavigationType type, bool isMainFrame) override
    {
        Q_UNUSED(type);
        // This pane owns a privileged settings bridge; no embedded documents.
        return isMainFrame && dt::isPrivilegedDocument(url) && url.host() == QLatin1String("settings");
    }
};

} // namespace

SettingsPanel::SettingsPanel(AppCore* core, BrowserWindow* owner, QWidget* parent)
    : QWidget(parent), m_core(core), m_owner(owner)
{
    setObjectName(QStringLiteral("dtSettingsPanel"));
    setAttribute(Qt::WA_TranslucentBackground, true);
    hide();

    const ThemeColors c = m_core ? m_core->theme()->colors() : ThemeColors{};
    auto* root = new QVBoxLayout(this);
    m_root = root;
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    m_header = new QFrame(this);
    m_header->setObjectName(QStringLiteral("dtSettingsHeader"));
    m_header->setFixedHeight(50);
    auto* hl = new QHBoxLayout(m_header);
    hl->setContentsMargins(18, 8, 10, 8);
    hl->setSpacing(8);
    auto* title = new QLabel(I18n::t(QStringLiteral("Настройки")), m_header);
    title->setObjectName(QStringLiteral("dtSettingsTitle"));
    QFont tf = title->font();
    tf.setPixelSize(14);
    tf.setWeight(QFont::DemiBold);
    title->setFont(tf);
    auto* closeBtn = new IconButton(QStringLiteral("x"), c.muted, c.text,
                                    I18n::t(QStringLiteral("Закрыть настройки (Esc)")), 16, m_header);
    closeBtn->setObjectName(QStringLiteral("dtSettingsClose"));
    closeBtn->setButtonSize(30, 30);
    closeBtn->setFocusPolicy(Qt::NoFocus);
    hl->addWidget(title);
    hl->addStretch(1);
    hl->addWidget(closeBtn);
    root->addWidget(m_header);

    auto* sep = new QFrame(this);
    sep->setObjectName(QStringLiteral("dtSettingsSep"));
    sep->setFixedHeight(1);
    root->addWidget(sep);

    m_view = new QWebEngineView(this);
    m_view->setObjectName(QStringLiteral("dtSettingsView"));
    auto* page = new SettingsWebPage(m_owner ? m_owner->context()->profile() : nullptr, m_view);
    m_page = page;
    m_page->setBackgroundColor(c.bgDeep);
    auto* channel = new QWebChannel(m_page);
    auto* bridge = new PageBridge(m_core, nullptr, m_page, channel, m_owner);
    channel->registerObject(QStringLiteral("deep"), bridge);
    m_page->setWebChannel(channel);
    m_view->setPage(m_page);
    root->addWidget(m_view, 1);

    connect(closeBtn, &QAbstractButton::clicked, this, &SettingsPanel::closeAnimated);
    connect(m_page, &QWebEnginePage::loadFinished, this, [this](bool ok) {
        if (!ok) return;
        if (!m_pendingSection.isEmpty()) {
            const QString s = m_pendingSection;
            m_pendingSection.clear();
            applySection(s);
        }
    });
    connect(m_page, &QWebEnginePage::urlChanged, this, [this](const QUrl& u) {
        if (u.scheme() == QLatin1String("deeptiz") && u.host() == QLatin1String("settings")) m_loaded = true;
    });

    refreshTheme();
    syncGeometry(false);
}

SettingsPanel::~SettingsPanel()
{
    stopAnim();
}

void SettingsPanel::refreshLanguage()
{
    if (m_page) m_page->runJavaScript(QStringLiteral("window.DT && window.DT.applyLanguage && window.DT.applyLanguage('%1');").arg(I18n::language()));
}

void SettingsPanel::refreshTheme()
{
    if (!m_owner) return;
    const ThemeColors c = m_core ? m_core->theme()->colors() : ThemeColors{};
    if (m_page) m_page->setBackgroundColor(c.bgDeep);
    if (m_passwords) m_passwords->refreshTheme();
    if (m_header) {
        m_header->setStyleSheet(QStringLiteral(
            "QFrame#dtSettingsHeader { background: transparent; border: none; }"
            "QLabel#dtSettingsTitle { color: %1; background: transparent; }").arg(c.text.name()));
        if (auto* closeBtn = m_header->findChild<IconButton*>(QStringLiteral("dtSettingsClose"))) {
            closeBtn->setColors(c.muted, c.text);
        }
    }
    setStyleSheet(QStringLiteral(
        "QFrame#dtSettingsSep { background: rgba(235,235,240,0.10); border: none; }"
        "QWebEngineView#dtSettingsView { background: transparent; border: none; }"));
    update();
    if (auto* title = findChild<QLabel*>(QStringLiteral("dtSettingsTitle"))) title->setText(I18n::t(QStringLiteral("Настройки")));
    if (m_header) {
        if (auto* closeBtn = m_header->findChild<IconButton*>(QStringLiteral("dtSettingsClose")))
            closeBtn->setToolTip(I18n::t(QStringLiteral("Закрыть настройки (Esc)")));
    }
}

int SettingsPanel::panelWidth() const
{
    QWidget* host = parentWidget();
    const int hostW = host ? host->width() : 900;
    const int preferred = qBound(360, hostW * 44 / 100, 520);
    return qMin(preferred, qMax(300, hostW - 32));
}

QPoint SettingsPanel::targetPoint() const
{
    QWidget* host = parentWidget();
    if (!host) return QPoint(0, 8);
    return QPoint(host->width() - width() - 8, 8);
}

QPoint SettingsPanel::hiddenPoint() const
{
    QWidget* host = parentWidget();
    if (!host) return QPoint(width(), 8);
    return QPoint(host->width() + 8, 8);
}

void SettingsPanel::applyFontUpdate(const QString& js)
{
    if (m_page && !js.isEmpty()) m_page->runJavaScript(js);
}

void SettingsPanel::applyTypingUpdate(const QString& js)
{
    if (m_page && !js.isEmpty()) m_page->runJavaScript(js);
}

void SettingsPanel::syncGeometry(bool animate)
{
    QWidget* host = parentWidget();
    if (!host) return;
    const int w = panelWidth();
    const int h = qMax(200, host->height() - 16);
    setFixedSize(w, h);
    const QPoint target = targetPoint();
    if (!isVisible() && !animate) {
        move(hiddenPoint());
        return;
    }
    if (!animate) {
        stopAnim();
        move(target);
        return;
    }
    stopAnim();
    auto* anim = new QPropertyAnimation(this, "pos", this);
    anim->setDuration(250);
    anim->setStartValue(hiddenPoint());
    anim->setEndValue(target);
    anim->setEasingCurve(QEasingCurve::OutCubic);
    m_anim = anim;
    connect(anim, &QPropertyAnimation::finished, this, [this, anim]() {
        if (m_anim == anim) m_anim = nullptr;
    });
    anim->start(QAbstractAnimation::DeleteWhenStopped);
}

void SettingsPanel::stopAnim()
{
    if (m_anim) {
        m_anim->stop();
        m_anim = nullptr;
    }
}

void SettingsPanel::applySection(const QString& section)
{
    if (!m_page || section.isEmpty()) return;
    QString safe = section;
    safe.remove(QLatin1Char('\''));
    const QString js = QStringLiteral(
        "(()=>{const s='%1'; if(location.hash!=='#'+s) history.replaceState(null,'','#'+s);"
        "const a=document.querySelector('.nav a[data-panel=\"'+s+'\"]'); if(a) a.click();"
        "else window.dispatchEvent(new HashChangeEvent('hashchange'));})()").arg(safe);
    m_page->runJavaScript(js);
}

void SettingsPanel::open(const QString& section)
{
    m_closing = false;
    m_closingSignalPending = false;
    const QString hash = section.startsWith(QLatin1Char('#')) ? section.mid(1) : section;
    const bool passwordSection = hash == QLatin1String("passwords");
    if (passwordSection && (!m_owner || m_owner->isPrivate())) return;

    if (passwordSection) {
        if (!m_passwords) {
            m_passwords = new PasswordSettingsPage(m_core,m_owner,this);
            m_root->addWidget(m_passwords,1);
            connect(m_passwords,&PasswordSettingsPage::backRequested,this,[this]{open(QStringLiteral("privacy"));});
        }
        m_view->hide();
        m_passwords->show();
    } else {
        if (m_passwords) {m_passwords->deactivate();m_passwords->hide();}
        m_view->show();
        if (!m_loaded) {
            m_pendingSection = hash;
            const QUrl target(QStringLiteral("deeptiz://settings/") + (hash.isEmpty() ? QString() : QStringLiteral("#") + hash));
            m_view->setUrl(target);
            m_loaded = true;
        } else if (!hash.isEmpty()) {
            m_pendingSection = hash;
            applySection(hash);
        }
    }
    const bool wasVisible = isVisible();
    syncGeometry(false);
    show();
    raise();
    if (!wasVisible && m_core && m_core->theme()->animations()) {
        syncGeometry(true);
    } else {
        syncGeometry(false);
    }
    if (passwordSection) {
        m_passwords->activate();
        m_passwords->setFocus(Qt::OtherFocusReason);
    } else m_view->setFocus(Qt::OtherFocusReason);
}

void SettingsPanel::closeAnimated()
{
    if (!isVisible() || m_closing) return;
    if(m_passwords)m_passwords->maskAll();
    m_closing = true;
    const bool anim = m_core && m_core->theme()->animations();
    if (!anim) {
        hide();
        return;
    }
    stopAnim();
    auto* animObj = new QPropertyAnimation(this, "pos", this);
    animObj->setDuration(210);
    animObj->setStartValue(pos());
    animObj->setEndValue(hiddenPoint());
    animObj->setEasingCurve(QEasingCurve::InOutCubic);
    m_anim = animObj;
    connect(animObj, &QPropertyAnimation::finished, this, [this, animObj]() {
        if (m_anim == animObj) m_anim = nullptr;
        if (m_closing) hide();
    });
    animObj->start(QAbstractAnimation::DeleteWhenStopped);
}

void SettingsPanel::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    QPainterPath path;
    path.addRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 16, 16);
    setMask(QRegion(path.toFillPolygon().toPolygon()));
}

void SettingsPanel::hideEvent(QHideEvent* event)
{
    if(m_passwords)m_passwords->deactivate();
    stopAnim();
    m_closing = false;
    QWidget::hideEvent(event);
    if (m_closingSignalPending) {
        m_closingSignalPending = false;
        emit closed();
    }
}

void SettingsPanel::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);
    if (!m_owner) return;
    const ThemeColors c = m_core ? m_core->theme()->colors() : ThemeColors{};
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    QPainterPath path;
    path.addRoundedRect(QRectF(rect()), 16, 16);
    // Плотный тёмный фон панели в тон теме, без белой обводки.
    QColor bg = c.bgDeep;
    bg.setAlpha(252);
    p.fillPath(path, bg);
}
