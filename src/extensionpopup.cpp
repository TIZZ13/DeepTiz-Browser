#include "extensionpopup.h"
#include "appcore.h"
#include "extensionmanager.h"
#include "internalpages.h"
#include "theme.h"
#include "i18n.h"

#include <QFrame>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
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
    ExtensionPopupPage(AppCore* core, QWebEngineProfile* profile, QObject* parent)
        : QWebEnginePage(profile, parent), m_core(core) {}

protected:
    void javaScriptConsoleMessage(JavaScriptConsoleMessageLevel level, const QString& message,
                                  int lineNumber, const QString& sourceID) override
    {
        Q_UNUSED(level);
        Q_UNUSED(lineNumber);
        Q_UNUSED(sourceID);
        if (message.startsWith(QStringLiteral("__DT_EXT_STORAGE__")) && m_core && m_core->extensions()) {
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
            std::fprintf(stderr, "[DeepTiz popup] console: %s\n", qPrintable(message));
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
    auto* lay = new QVBoxLayout(m_frame);
    lay->setContentsMargins(1, 1, 1, 1);
    lay->setSpacing(0);

    const ThemeColors c = m_core && m_core->theme() ? m_core->theme()->colors() : ThemeColors{};
    m_frame->setStyleSheet(QStringLiteral(
        "QFrame#dtExtPopupFrame { background: %1; border: 1px solid rgba(235,235,240,0.18); border-radius: 12px; }")
        .arg(c.bgBase.name()));

    m_profile = new QWebEngineProfile(this);
    m_profile->setSpellCheckEnabled(false);
    m_profile->setPushServiceEnabled(false);
    m_profile->installUrlSchemeHandler(QByteArrayLiteral("deeptiz"),
        new InternalSchemeHandler(core ? core->extensions() : nullptr, m_profile));

    m_page = new ExtensionPopupPage(core, m_profile, m_frame);
    m_view = new QWebEngineView(m_frame);
    m_view->setPage(m_page);
    lay->addWidget(m_view);

    connect(m_view, &QWebEngineView::loadFinished, this, [this](bool ok) {
        if (!ok && m_page) {
            m_page->setHtml(QStringLiteral("<html><body style=\"background:#18181b;color:#e8e8ea;font-family:sans-serif;padding:24px\">")
                            + I18n::t(QStringLiteral("Не удалось открыть страницу расширения.")) + QStringLiteral("</body></html>"));
        }
    });
}

ExtensionPopup::~ExtensionPopup()
{
    if (m_view && m_page) m_view->setPage(nullptr);
}

void ExtensionPopup::openPage(const QString& id, const QString& page, const QString& title,
                              QWidget* anchor, bool options)
{
    if (!m_core || !m_core->extensions() || id.isEmpty() || page.isEmpty() || !m_profile || !m_page)
        return;

    QWebEngineScript script;
    script.setName(QStringLiteral("DeepTizExtPageShim"));
    script.setSourceCode(m_core->extensions()->pageShimScript(id));
    script.setInjectionPoint(QWebEngineScript::DocumentCreation);
    script.setWorldId(QWebEngineScript::MainWorld);
    script.setRunsOnSubFrames(false);
    m_profile->scripts()->insert(script);

    setWindowTitle(title);
    int width = options ? 720 : 380;
    int height = options ? 580 : 480;
    if (QScreen* screen = QGuiApplication::screenAt(anchor ? anchor->mapToGlobal(QPoint(0, 0)) : QCursor::pos())) {
        const QRect avail = screen->availableGeometry();
        width = qMin(width, qMax(280, avail.width() - 24));
        height = qMin(height, qMax(240, avail.height() - 24));
    }
    resize(width, height);

    QPoint pos = anchor ? anchor->mapToGlobal(QPoint(anchor->width() / 2 - width / 2, anchor->height() + 8))
                        : QCursor::pos();
    if (QScreen* screen = QGuiApplication::screenAt(pos)) {
        const QRect avail = screen->availableGeometry();
        pos.setX(qBound(avail.left() + 6, pos.x(), avail.right() - width - 6));
        const QPoint topLeft = anchor ? anchor->mapToGlobal(QPoint(0, 0)) : pos;
        if (pos.y() + height > avail.bottom() - 6) {
            const int above = topLeft.y() - height - 8;
            pos.setY(above >= avail.top() + 6 ? above : qMax(avail.top() + 6, avail.bottom() - height - 6));
        }
    }
    move(pos);
    m_page->load(QUrl(QStringLiteral("deeptiz://ext/%1/%2").arg(id, page)));
    show();
    raise();
    activateWindow();
    m_view->setFocus();
}
