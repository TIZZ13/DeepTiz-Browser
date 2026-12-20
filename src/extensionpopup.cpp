#include "extensionpopup.h"
#include "appcore.h"
#include "extensionmanager.h"
#include "internalpages.h"
#include "theme.h"
#include "i18n.h"

#include <QCursor>
#include <QFrame>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainterPath>
#include <QPointer>
#include <QRegion>
#include <QResizeEvent>
#include <QScreen>
#include <QUrl>
#include <QVBoxLayout>
#include <QWebEnginePage>
#include <QWebEngineProfile>
#include <QWebEngineScript>
#include <QWebEngineScriptCollection>
#include <QWebEngineSettings>
#include <QWebEngineView>

#include <cstdio>

class ExtensionPopupPage : public QWebEnginePage
{
public:
    ExtensionPopupPage(AppCore* core, QWebEngineProfile* profile, QObject* parent = nullptr)
        : QWebEnginePage(profile, parent), m_core(core)
    {
    }

protected:
    void javaScriptConsoleMessage(JavaScriptConsoleMessageLevel level, const QString& message,
                                  int lineNumber, const QString& sourceID) override
    {
        Q_UNUSED(level);
        Q_UNUSED(sourceID);
        if (message.startsWith(QLatin1String("__DT_EXT_STORAGE__")) && m_core && m_core->extensions()) {
            const QString rest = message.mid(18);
            const QString token = m_core->extensions()->storageToken();
            if (!token.isEmpty() && rest.startsWith(token)) {
                const QJsonDocument doc = QJsonDocument::fromJson(rest.mid(token.size()).toUtf8());
                if (doc.isObject()) {
                    const QJsonObject o = doc.object();
                    const QString id = o.value(QStringLiteral("id")).toString();
                    const QJsonObject data = o.value(QStringLiteral("data")).toObject();
                    if (!id.isEmpty()) m_core->extensions()->updateStorage(id, data);
                }
            }
            return;
        }
        if (qEnvironmentVariableIsSet("DEEPTIZ_DEBUG")) {
            std::fprintf(stderr, "[DeepTiz popup] console: %s (line %d)\n",
                         qPrintable(message), lineNumber);
        }
    }

private:
    AppCore* m_core = nullptr;
};

ExtensionPopup::ExtensionPopup(AppCore* core, QWidget* parent)
    : QWidget(parent), m_core(core)
{
    setWindowFlags(Qt::Popup | Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setAttribute(Qt::WA_DeleteOnClose, true);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    m_frame = new QFrame(this);
    m_frame->setObjectName(QStringLiteral("dtExtPopupFrame"));
    root->addWidget(m_frame);

    const ThemeColors c = m_core && m_core->theme() ? m_core->theme()->colors() : ThemeColors{};
    m_frame->setStyleSheet(QStringLiteral(
        "QFrame#dtExtPopupFrame { background: %1; border: 1px solid rgba(235,235,240,0.18); border-radius: 12px; }")
        .arg(c.bgBase.name()));
    auto* lay = new QVBoxLayout(m_frame);
    lay->setContentsMargins(1, 1, 1, 1);
    lay->setSpacing(0);

    m_profile = new QWebEngineProfile(this);
    m_profile->setSpellCheckEnabled(false);
    m_profile->setPushServiceEnabled(false);
    m_profile->installUrlSchemeHandler(QByteArrayLiteral("deeptiz"),
                                       new InternalSchemeHandler(m_core ? m_core->extensions() : nullptr, m_profile));

    m_page = new ExtensionPopupPage(m_core, m_profile, m_frame);
    m_page->setBackgroundColor(Qt::transparent);
    m_view = new QWebEngineView(m_frame);
    m_view->setPage(m_page);
    m_view->setStyleSheet(QStringLiteral("background: transparent; border: none;"));
    lay->addWidget(m_view);

    connect(m_page, &QWebEnginePage::loadFinished, this, [this](bool ok) {
        if (!ok) {
            m_page->setHtml(QStringLiteral(
                "<!doctype html><html><body style=\"margin:0;background:#18181b;color:#e8e8ea;"
                "font:14px sans-serif;padding:16px;\">%1</body></html>")
                .arg(I18n::t(QStringLiteral("Не удалось открыть страницу расширения."))));
            return;
        }
        const QString js = QStringLiteral(
            "(function(){"
            "var de=document.documentElement,b=document.body;"
            "function rad(el){if(!el)return 0;var c=getComputedStyle(el);return Math.max(parseFloat(c.borderTopLeftRadius)||0,parseFloat(c.borderTopRightRadius)||0,parseFloat(c.borderBottomLeftRadius)||0,parseFloat(c.borderBottomRightRadius)||0);}"
            "function tr(x){return !x||x==='transparent'||x==='rgba(0, 0, 0, 0)';}"
            "var r=Math.max(rad(de),rad(b));"
            "if(r<4&&b&&b.firstElementChild)r=Math.max(r,rad(b.firstElementChild));"
            "var tb=b?getComputedStyle(b).backgroundColor:'';"
            "var th=de?getComputedStyle(de).backgroundColor:'';"
            "var rounded=r>=4||(tr(tb)&&tr(th));"
            "var w=Math.max(de?de.scrollWidth:0,b?b.scrollWidth:0);"
            "var h=Math.max(de?de.scrollHeight:0,b?b.scrollHeight:0);"
            "var bw=0,bh=0;"
            "if(rounded&&b){"
            "var sx=window.scrollX||0,sy=window.scrollY||0;"
            "var list=[b].concat(Array.prototype.slice.call(b.querySelectorAll('*')));"
            "for(var i=0;i<list.length;i++){var el=list[i];var c=getComputedStyle(el);"
            "if(c.display==='none'||c.visibility==='hidden'||parseFloat(c.opacity)===0)continue;"
            "var bgc=c.backgroundColor;var trbg=!bgc||bgc==='transparent'||bgc==='rgba(0, 0, 0, 0)';"
            "var bwd=(parseFloat(c.borderTopWidth)||0)+(parseFloat(c.borderRightWidth)||0)+(parseFloat(c.borderBottomWidth)||0)+(parseFloat(c.borderLeftWidth)||0);"
            "var own=false;for(var j=0;j<el.childNodes.length;j++){var n=el.childNodes[j];if(n.nodeType===3&&n.textContent&&n.textContent.trim()){own=true;break;}}"
            "if(el===b&&trbg&&bwd<=0&&rad(el)<4&&!own)continue;"
            "if(!own&&trbg&&bwd<=0&&rad(el)<4)continue;"
            "var r=el.getBoundingClientRect();if(r.width<=0||r.height<=0)continue;"
            "bw=Math.max(bw,Math.ceil(r.right+sx));bh=Math.max(bh,Math.ceil(r.bottom+sy));}"
            "}"
            "return JSON.stringify({w:w,h:h,bw:bw,bh:bh,rounded:rounded});"
            "})()");
        QPointer<ExtensionPopup> self(this);
        m_page->runJavaScript(js, [self](const QVariant& value) {
            if (!self) return;
            const QJsonDocument doc = QJsonDocument::fromJson(value.toString().toUtf8());
            const QJsonObject o = doc.object();
            int w = o.value(QStringLiteral("w")).toInt();
            int h = o.value(QStringLiteral("h")).toInt();
            const int bw = o.value(QStringLiteral("bw")).toInt();
            const int bh = o.value(QStringLiteral("bh")).toInt();
            const bool rounded = o.value(QStringLiteral("rounded")).toBool();
            if (rounded && bw > 10 && bh > 10) {
                w = bw;
                h = bh;
            }
            self->applyRoundedState(rounded);
            QSize desired = self->size();
            if (w > 40 && h > 40) {
                const int extra = rounded ? 0 : 2;
                const int minW = rounded ? 140 : 220;
                const int minH = rounded ? 90 : 160;
                desired = QSize(qBound(minW, w + extra, 900), qBound(minH, h + extra, 700));
            }
            self->placeWithinOwner(desired);
            if (qEnvironmentVariableIsSet("DEEPTIZ_DEBUG")) {
                std::fprintf(stderr, "[DeepTiz popup] layout w=%d h=%d rounded=%d pos=%d,%d\n",
                             self->width(), self->height(), rounded ? 1 : 0, self->x(), self->y());
            }
        });
    });
}

ExtensionPopup::~ExtensionPopup()
{
    if (m_view && m_page) m_view->setPage(nullptr);
}

void ExtensionPopup::openPage(const QString& id, const QString& page, const QString& title,
                              QWidget* anchor, bool options)
{
    if (!m_page || !m_profile || id.isEmpty() || page.isEmpty()) return;
    m_anchor = anchor;
    setWindowTitle(title);

    QWebEngineScript script;
    script.setName(QStringLiteral("DeepTizExtPageShim"));
    script.setSourceCode(m_core && m_core->extensions() ? m_core->extensions()->pageShimScript(id) : QString());
    script.setInjectionPoint(QWebEngineScript::DocumentCreation);
    script.setWorldId(QWebEngineScript::MainWorld);
    script.setRunsOnSubFrames(false);
    m_profile->scripts()->insert(script);

    const QSize initial(options ? QSize(720, 580) : QSize(380, 480));
    placeWithinOwner(initial);
    m_page->load(QUrl(QStringLiteral("deeptiz://%1/%2").arg(id, page)));
    show();
    raise();
    activateWindow();
    m_view->setFocus();
}

void ExtensionPopup::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    updateRoundedMask();
}

void ExtensionPopup::applyRoundedState(bool rounded)
{
    m_pageRounded = rounded;
    if (auto* lay = qobject_cast<QVBoxLayout*>(m_frame->layout())) {
        const int m = rounded ? 0 : 1;
        lay->setContentsMargins(m, m, m, m);
    }
    if (rounded) {
        m_frame->setStyleSheet(QStringLiteral(
            "QFrame#dtExtPopupFrame { background: transparent; border: none; border-radius: 0px; }"));
    } else {
        const ThemeColors c = m_core && m_core->theme() ? m_core->theme()->colors() : ThemeColors{};
        m_frame->setStyleSheet(QStringLiteral(
            "QFrame#dtExtPopupFrame { background: %1; border: 1px solid rgba(235,235,240,0.18); border-radius: 12px; }")
            .arg(c.bgBase.name()));
    }
    updateRoundedMask();
}

void ExtensionPopup::updateRoundedMask()
{
    if (m_pageRounded) {
        clearMask();
        return;
    }
    if (width() <= 0 || height() <= 0) return;
    QPainterPath path;
    path.addRoundedRect(QRectF(rect()), 12.0, 12.0);
    setMask(QRegion(path.toFillPolygon().toPolygon()));
}

void ExtensionPopup::placeWithinOwner(const QSize& desiredIn)
{
    QSize desired = desiredIn;
    QWidget* owner = m_anchor ? m_anchor->window() : nullptr;
    const QPoint ref = m_anchor
        ? m_anchor->mapToGlobal(QPoint(m_anchor->width() / 2, m_anchor->height()))
        : QCursor::pos();
    QScreen* screen = QGuiApplication::screenAt(ref);
    if (!screen) screen = QGuiApplication::primaryScreen();
    QRect area = screen ? screen->availableGeometry() : QRect(0, 0, 1920, 1080);
    if (owner && owner->isVisible()) {
        const QRect ownerRect(owner->mapToGlobal(QPoint(0, 0)), owner->size());
        const QRect allowed = ownerRect.adjusted(8, 8, -8, -8);
        if (allowed.width() >= 200 && allowed.height() >= 140) {
            const QRect intersected = area.intersected(allowed);
            if (intersected.width() >= 200 && intersected.height() >= 140) area = intersected;
        }
    }
    desired.setWidth(qMin(desired.width(), qMax(180, area.width())));
    desired.setHeight(qMin(desired.height(), qMax(120, area.height())));
    if (size() != desired) resize(desired);

    int x = ref.x();
    int y = ref.y();
    if (m_anchor) {
        const QPoint tl = m_anchor->mapToGlobal(QPoint(0, 0));
        x = tl.x() + (m_anchor->width() - width()) / 2;
        y = tl.y() + m_anchor->height() + 8;
        if (y + height() > area.bottom() + 1) y = tl.y() - height() - 8;
    }
    const int maxX = qMax(area.left(), area.right() - width() + 1);
    const int maxY = qMax(area.top(), area.bottom() - height() + 1);
    x = qBound(area.left(), x, maxX);
    y = qBound(area.top(), y, maxY);
    move(x, y);
    updateRoundedMask();
}
