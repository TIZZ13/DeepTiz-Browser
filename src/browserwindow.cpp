#include <memory>
#include "browserwindow.h"
#include "bookmarkupdates.h"
#include "browserprompt.h"
#include "passwordvault.h"
#include "extensionpopup.h"
#include "extensionspanel.h"
#include "extensionmanager.h"
#include "browsertab.h"
#include "adblocker.h"
#include "appcore.h"
#include "browsercontext.h"
#include "commandpalette.h"
#include "downloadmanager.h"
#include "downloadspanel.h"
#include "icons.h"
#include "settings.h"
#include "settingspanel.h"
#include "splashoverlay.h"
#include "stores.h"
#include "tabstrip.h"
#include "theme.h"
#include "toolbar.h"
#include "util.h"
#include "widgets.h"

#ifdef DEEPTIZ_HAVE_KF6
#include <KWindowEffects>
#endif
#ifdef Q_OS_WIN
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <qt_windows.h>
#  include <dwmapi.h>
#endif

#include <QAbstractAnimation>
#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QCursor>
#include <QDir>
#include <QDialog>
#include <QDateTime>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontMetrics>
#include <QFrame>
#include <QGraphicsOpacityEffect>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QIcon>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLineEdit>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPageLayout>
#include <QPageSize>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QPointer>
#include <QResizeEvent>
#include <QSaveFile>
#include <QScreen>
#include <QStandardPaths>
#include <QScrollArea>
#include <QScrollBar>
#include <QShortcut>
#include <QSplitter>
#include <QStackedWidget>
#include <QSvgRenderer>
#include <QTimer>
#include <QVariantAnimation>
#include <QVBoxLayout>
#include <QWebEngineFullScreenRequest>
#include <QWebEngineHistory>
#include <QWebEngineNewWindowRequest>
#include <QWebEnginePage>
#include <QWebEngineProfile>
#include <QWebEngineSettings>
#include <QWebEngineView>
#include <QWindow>

#include <cstdio>
#include <memory>
#include "i18n.h"

namespace {

QString hexCss(const QColor& c)
{
    return c.name(QColor::HexRgb);
}

QPixmap logoPixmap(int logicalSize)
{
    qreal dpr = qApp ? qApp->devicePixelRatio() : 1.0;
    if (dpr <= 0) dpr = 1.0;
    const int px = qMax(1, qRound(logicalSize * dpr));
    QPixmap pm(px, px);
    pm.fill(Qt::transparent);
    QSvgRenderer renderer(QStringLiteral(":/images/logo.svg"));
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    if (renderer.isValid()) renderer.render(&p, QRectF(0, 0, px, px));
    p.end();
    pm.setDevicePixelRatio(dpr);
    return pm;
}

class TitleBar : public PanelWidget
{
public:
    using PanelWidget::PanelWidget;

protected:
    void mousePressEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && window() && window()->windowHandle()) {
            window()->windowHandle()->startSystemMove();
            event->accept();
            return;
        }
        PanelWidget::mousePressEvent(event);
    }

    void mouseDoubleClickEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && window()) {
            if (window()->isMaximized() || window()->isFullScreen()) window()->showNormal();
            else window()->showMaximized();
            event->accept();
            return;
        }
        PanelWidget::mouseDoubleClickEvent(event);
    }
};

class ResizeHandle : public QWidget
{
public:
    ResizeHandle(Qt::Edges edges, QWidget* parent)
        : QWidget(parent), m_edges(edges)
    {
        setAttribute(Qt::WA_TranslucentBackground, true);
        Qt::CursorShape cursor = Qt::ArrowCursor;
        const bool left = edges.testFlag(Qt::LeftEdge);
        const bool right = edges.testFlag(Qt::RightEdge);
        const bool top = edges.testFlag(Qt::TopEdge);
        const bool bottom = edges.testFlag(Qt::BottomEdge);
        if ((left && top) || (right && bottom)) cursor = Qt::SizeFDiagCursor;
        else if ((right && top) || (left && bottom)) cursor = Qt::SizeBDiagCursor;
        else if (left || right) cursor = Qt::SizeHorCursor;
        else if (top || bottom) cursor = Qt::SizeVerCursor;
        setCursor(cursor);
    }

protected:
    void mousePressEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && window() && window()->windowHandle()) {
            window()->windowHandle()->startSystemResize(m_edges);
            event->accept();
            return;
        }
        QWidget::mousePressEvent(event);
    }

private:
    Qt::Edges m_edges;
};

} // namespace

/* ------------------------------- construction ------------------------------ */

BrowserWindow::BrowserWindow(AppCore* core, bool privateMode, QWidget* parent, bool deferContext)
    : QWidget(parent), m_core(core), m_private(privateMode)
{
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setAttribute(Qt::WA_DeleteOnClose, true);
    if (qEnvironmentVariableIsSet("DEEPTIZ_TEST_NOACTIVATE")) {
        setAttribute(Qt::WA_ShowWithoutActivating, true);
    }
    setMinimumSize(900, 600);
    resize(1320, 860);
    setWindowIcon(QIcon(QStringLiteral(":/images/logo-64.png")));

    if (!deferContext) createContextIfNeeded();

    if (QScreen* screen = QGuiApplication::primaryScreen()) {
        const QRect avail = screen->availableGeometry();
        move(avail.center() - QPoint(width() / 2, height() / 2));
    }

    buildUi();
    setupShortcuts();

    connect(m_core->theme(), &Theme::changed, this, &BrowserWindow::onThemeChanged);
    connect(m_core->settings(), &Settings::changed, this, &BrowserWindow::onSettingsChanged);
    connect(m_core->bookmarks(), &BookmarkStore::changed, this, &BrowserWindow::refreshBookmarkUi);
    connect(m_core->history(), &HistoryStore::changed, this, &BrowserWindow::updateAddressSuggestions);
    connect(m_core->searchHistory(), &SearchHistoryStore::changed, this, &BrowserWindow::updateAddressSuggestions);
    connect(m_core,&AppCore::faviconChanged,this,[this](const QString& host){
        if(m_bookmarksBar)m_bookmarksBar->refreshFavicon(host);
    });
    connect(m_core->downloads(), &DownloadManager::downloadStarted, this, [this](quint32) {
        m_downloadDismissed = false;
        updateDownloadsButton();
        if (isVisible() && isActiveWindow() && !m_mediaFullScreen) {
            QTimer::singleShot(80, this, [this]() {
                if (!isVisible() || !isActiveWindow() || m_mediaFullScreen) return;
                if (!m_downloadsPanel || !m_downloadsPanel->isVisible()) showDownloadsPanel();
            });
        }
    });
    connect(m_core->downloads(), &DownloadManager::changed, this, [this]() {
        refreshDownloadBarVisibility();
        updateDownloadsButton();
    });

    applyAppearanceSettings();
    applyThemeEverywhere();
    refreshBookmarkUi();
    refreshDownloadBarVisibility();
    applyChromeVisibility();
    updateDownloadsButton();

    // Освобождение памяти фоновых вкладок: порог простоя зависит от объёма
    // ОЗУ (на машинах с 2–4 ГБ фоновые вкладки выгружаются раньше).
    m_memoryTimer = new QTimer(this);
    const int envSecsInit = qEnvironmentVariableIntValue("DEEPTIZ_DISCARD_SECS");
    const bool lowMemory = dt::memoryTier(dt::totalMemoryMb()) >= 2;
    m_memoryTimer->setInterval(envSecsInit > 0 ? 500 : (lowMemory ? 5000 : 10000));
    connect(m_memoryTimer, &QTimer::timeout, this, &BrowserWindow::discardIdleTabs);
    m_memoryTimer->start();

    // Автосохранение сеанса, чтобы аварийное завершение не теряло вкладки.
    m_sessionTimer = new QTimer(this);
    m_sessionTimer->setInterval(20000);
    connect(m_sessionTimer, &QTimer::timeout, this, [this]() {
        if (!m_private && isVisible() && m_current && !isMinimized()) m_core->captureSession(this);
    });
    m_sessionTimer->start();
    updateAddressSuggestions();

}

void BrowserWindow::discardIdleTabs()
{
    const qint64 totalMb = dt::totalMemoryMb();
    const qint64 availMb = dt::availableMemoryMb();
    const int tier = dt::memoryTier(totalMb);
    qint64 secs = tier >= 3 ? 30 : tier == 2 ? 60 : tier == 1 ? 180 : 300;
    // При реальной нехватке свободной ОЗУ выгружаем фоновые вкладки быстрее,
    // даже если на машине формально много памяти.
    if (totalMb > 0 && availMb > 0) {
        if (availMb < 350 || availMb * 100 / totalMb < 8) secs = qMin<qint64>(secs, 15);
        else if (availMb < 600 || availMb * 100 / totalMb < 15) secs = qMin<qint64>(secs, 60);
    }
    const int envSecs = qEnvironmentVariableIntValue("DEEPTIZ_DISCARD_SECS");
    const qint64 limitMs = (envSecs > 0 ? qint64(envSecs) : secs) * 1000;
    for (BrowserTab* tab : std::as_const(m_tabs)) {
        if (!tab || isTabVisibleInSplit(tab) || tab->isDiscarded()) continue;
        if (!tab->canDiscard()) continue;
        if (tab->frozenForMs() < limitMs) continue;
        tab->discard();
    }
}

void BrowserWindow::createContextIfNeeded()
{
    if (m_context) return;
    if (m_private) {
        m_context = new BrowserContext(m_core, true, this);
        m_ownsContext = true;
    } else {
        m_context = m_core->persistentContext();
    }
}

BrowserWindow::~BrowserWindow()
{
    m_startReusePending=false;
    delete m_extensionsPanel;
    m_extensionsPanel = nullptr;
    delete m_settingsPanel;
    m_settingsPanel = nullptr;
    // Destroy tabs (pages/views) before the private profile they belong to.
    for (BrowserTab* tab : std::as_const(m_tabs)) {
        delete tab;
    }
    m_tabs.clear();
    m_itemToTab.clear();
    m_tabToItem.clear();
    m_current = nullptr;
    if (m_ownsContext && m_context) {
        delete m_context;
        m_context = nullptr;
    }
}

void BrowserWindow::buildUi()
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    buildTitleBar();
    root->addWidget(m_titleBar);

    buildBody();
    root->addWidget(m_body, 1);

    const QList<Qt::Edges> edges = {
        Qt::LeftEdge, Qt::RightEdge, Qt::TopEdge, Qt::BottomEdge,
        Qt::LeftEdge | Qt::TopEdge, Qt::RightEdge | Qt::TopEdge,
        Qt::LeftEdge | Qt::BottomEdge, Qt::RightEdge | Qt::BottomEdge
    };
    for (Qt::Edges e : edges) {
        auto* h = new ResizeHandle(e, this);
        h->show();
        h->raise();
        m_resizeHandles.append(h);
    }
}

void BrowserWindow::buildTitleBar()
{
    Theme* th = m_core->theme();
    const ThemeColors c = th->colors();

    auto* title = new TitleBar(th, this);
    m_titleBar = title;
    m_titleBar->setUseSurfaceAlt(false);
    m_titleBar->setCorners(16, 16, 0, 0);
    m_titleBar->setBorderEdges(false, true, false, false);
    m_titleBar->setFixedHeight(44);

    m_titleLayout = new QHBoxLayout(m_titleBar);
    m_titleLayout->setContentsMargins(10, 0, 8, 0);
    m_titleLayout->setSpacing(4);

    m_logo = new QLabel(m_titleBar);
    m_logo->setFixedSize(22, 22);
    m_logo->setAlignment(Qt::AlignCenter);
    m_logo->setPixmap(logoPixmap(20));
    m_logo->setAttribute(Qt::WA_TranslucentBackground, true);

    m_menuButton = new IconButton(QStringLiteral("menu"), c.muted, c.text,
                                  I18n::t(QStringLiteral("Меню браузера")), 18, m_titleBar);
    m_folderButton = new IconButton(QStringLiteral("folder"), c.muted, c.text,
                                    I18n::t(QStringLiteral("Новая папка вкладок (переместить текущую вкладку)")), 16, m_titleBar);
    m_folderButton->setButtonSize(28, 28);
    m_folderButton->setFocusPolicy(Qt::NoFocus);
    m_menuButton->setButtonSize(32, 30);
    connect(m_menuButton, &QAbstractButton::clicked, this, &BrowserWindow::showMenu);

    m_brandBox = new QWidget(m_titleBar);
    m_brandBox->setAttribute(Qt::WA_TranslucentBackground, true);
    auto* brandLay = new QHBoxLayout(m_brandBox);
    brandLay->setContentsMargins(4, 0, 0, 0);
    brandLay->setSpacing(8);
    m_brandLabel = new QLabel(QStringLiteral("DeepTiz Browser"), m_brandBox);
    QFont bf = m_brandLabel->font();
    bf.setPixelSize(13);
    bf.setWeight(QFont::Medium);
    m_brandLabel->setFont(bf);
    m_privateBadge = new QLabel(I18n::t(QStringLiteral("Приватное окно")), m_brandBox);
    QFont pbf = m_privateBadge->font();
    pbf.setPixelSize(11);
    pbf.setWeight(QFont::Medium);
    m_privateBadge->setFont(pbf);
    brandLay->addWidget(m_brandLabel);
    brandLay->addWidget(m_privateBadge);
    brandLay->addStretch(1);

    m_tabStrip = new TabStrip(th, false, m_titleBar);
    m_tabStrip->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    connect(m_tabStrip, &TabStrip::newTabRequested, this, &BrowserWindow::newTab);
    connect(m_tabStrip, &TabStrip::tabActivated, this, [this](TabItem* item) {
        if (BrowserTab* tab = m_itemToTab.value(item)) setCurrentTab(tab);
    });
    connect(m_tabStrip, &TabStrip::tabCloseRequested, this, [this](TabItem* item) {
        if (BrowserTab* tab = m_itemToTab.value(item)) closeTab(tab);
    });
    connect(m_tabStrip, &TabStrip::itemsReordered, this, [this]() {
        if (!m_tabStrip) return;
        QList<BrowserTab*> reordered;
        reordered.reserve(m_tabs.size());
        for (TabItem* it : m_tabStrip->items()) {
            BrowserTab* t = m_itemToTab.value(it, nullptr);
            if (t && !reordered.contains(t)) reordered.append(t);
        }
        for (BrowserTab* t : std::as_const(m_tabs)) {
            if (!reordered.contains(t)) reordered.append(t);
        }
        m_tabs = reordered;
        if (!m_private) m_core->captureSession(this);
    });
    connect(m_tabStrip, &TabStrip::tabContextMenuRequested, this, [this](TabItem* item, const QPoint& gp) {
        if (BrowserTab* tab = m_itemToTab.value(item)) showTabContextMenu(tab, gp);
    });
    connect(m_tabStrip, &TabStrip::folderContextMenuRequested, this, &BrowserWindow::showFolderContextMenu);
    connect(m_tabStrip, &TabStrip::folderToggled, this, &BrowserWindow::onFolderToggled);
    m_tabStrip->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_tabStrip, &QWidget::customContextMenuRequested, this, [this](const QPoint& p) {
        showTabStripContextMenu(m_tabStrip->mapToGlobal(p));
    });

    m_titleDrag = new DragPanel(m_titleBar);
    m_titleDrag->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    m_titleDrag->setMinimumWidth(12);

    m_minButton = new IconButton(QStringLiteral("minimize"), c.muted, c.text,
                                 I18n::t(QStringLiteral("Свернуть")), 16, m_titleBar);
    m_maxButton = new IconButton(QStringLiteral("maximize"), c.muted, c.text,
                                 I18n::t(QStringLiteral("Развернуть")), 16, m_titleBar);
    m_closeButton = new IconButton(QStringLiteral("close"), c.muted, c.text,
                                   I18n::t(QStringLiteral("Закрыть")), 16, m_titleBar);
    m_minButton->setButtonSize(36, 32);
    m_maxButton->setButtonSize(36, 32);
    m_closeButton->setButtonSize(36, 32);
    m_closeButton->setDangerHover(true);

    connect(m_folderButton, &QAbstractButton::clicked, this, [this]() {
        if (m_current) createFolderWithTab(m_current);
    });
    connect(m_minButton, &QAbstractButton::clicked, this, &QWidget::showMinimized);
    connect(m_maxButton, &QAbstractButton::clicked, this, [this]() {
        if (isMaximized() || isFullScreen()) showNormal();
        else showMaximized();
    });
    connect(m_closeButton, &QAbstractButton::clicked, this, &QWidget::close);

    m_titleLayout->addWidget(m_logo);
    m_titleLayout->addSpacing(2);
    m_titleLayout->addWidget(m_menuButton);
    m_titleLayout->addWidget(m_folderButton);
    m_titleLayout->addWidget(m_brandBox);
    m_titleLayout->addWidget(m_tabStrip, 1);
    m_titleLayout->addWidget(m_titleDrag, 1);
    m_titleLayout->addSpacing(4);
    m_titleLayout->addWidget(m_minButton);
    m_titleLayout->addWidget(m_maxButton);
    m_titleLayout->addWidget(m_closeButton);
}

void BrowserWindow::buildBody()
{
    Theme* th = m_core->theme();

    m_body = new QWidget(this);
    m_body->setAttribute(Qt::WA_TranslucentBackground, true);
    m_bodyLayout = new QHBoxLayout(m_body);
    m_bodyLayout->setContentsMargins(0, 0, 0, 0);
    m_bodyLayout->setSpacing(0);

    // Sidebar for vertical tabs (auto-hiding overlay on the left edge)
    m_sidebar = new PanelWidget(th, m_body);
    m_sidebar->setUseSurfaceAlt(false);
    m_sidebar->setCorners(0, 0, 0, 16);
    m_sidebar->setBorderEdges(false, false, false, true);
    auto* sideLay = new QVBoxLayout(m_sidebar);
    sideLay->setContentsMargins(0, 0, 0, 0);
    sideLay->setSpacing(0);

    m_sidebarScroll = new QScrollArea(m_sidebar);
    m_sidebarScroll->setFrameShape(QFrame::NoFrame);
    m_sidebarScroll->setWidgetResizable(true);
    m_sidebarScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_sidebarScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_sidebarScroll->setFocusPolicy(Qt::NoFocus);
    m_sidebarScroll->setStyleSheet(QStringLiteral(
        "QScrollArea { background: transparent; border: none; }"
        "QScrollArea > QWidget > QWidget { background: transparent; }"));
    m_sidebarScroll->viewport()->setStyleSheet(QStringLiteral("background: transparent;"));
    m_sidebarScroll->setMinimumWidth(0);
    sideLay->addWidget(m_sidebarScroll);
    m_sidebar->setMinimumWidth(0);
    m_sidebar->hide();
    m_sidebarAnim = new QPropertyAnimation(m_sidebar, "pos", this);
    m_sidebarAnim->setDuration(190);
    m_sidebarAnim->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_sidebarAnim, &QPropertyAnimation::finished, this, [this]() {
        if (m_sidebar && !m_sidebarShown) m_sidebar->hide();
    });
    m_sidebarTimer = new QTimer(this);
    m_sidebarTimer->setInterval(35);
    connect(m_sidebarTimer, &QTimer::timeout, this, &BrowserWindow::updateSidebarAutoHide);

    // Main area
    m_mainArea = new QWidget(m_body);
    m_mainArea->setAttribute(Qt::WA_TranslucentBackground, true);
    auto* mainLay = new QVBoxLayout(m_mainArea);
    mainLay->setContentsMargins(0, 0, 0, 0);
    mainLay->setSpacing(0);

    m_toolbar = new Toolbar(th, m_mainArea);
    m_bookmarksBar = new BookmarksBar(th, m_mainArea);
    m_bookmarksBar->setFaviconProvider([this](const QString& url) { return m_core->faviconForUrl(url); });
    m_viewSplit = new QSplitter(Qt::Horizontal, m_mainArea);
    m_viewSplit->setChildrenCollapsible(false);
    m_viewSplit->setHandleWidth(5);
    m_viewSplit->setStyleSheet(QStringLiteral(
        "QSplitter { background: transparent; }"
        "QSplitter::handle { background: rgba(255,255,255,0.055); }"
        "QSplitter::handle:hover { background: rgba(150,180,220,0.38); }"));
    m_viewStack = new QStackedWidget(m_viewSplit);
    m_viewStack->setAttribute(Qt::WA_TranslucentBackground, true);
    m_viewStack->setStyleSheet(QStringLiteral("QStackedWidget { background: transparent; }"));
    m_viewSplit->addWidget(m_viewStack);
    m_downloadBar = new DownloadBar(th, m_core->downloads(), m_mainArea);
    m_downloadBar->hide();

    mainLay->addWidget(m_toolbar);
    mainLay->addWidget(m_bookmarksBar);
    mainLay->addWidget(m_viewSplit, 1);
    mainLay->addWidget(m_downloadBar);

    m_bodyLayout->addWidget(m_mainArea, 1);

    connect(m_toolbar, &Toolbar::backRequested, this, &BrowserWindow::goBack);
    connect(m_toolbar, &Toolbar::forwardRequested, this, &BrowserWindow::goForward);
    connect(m_toolbar, &Toolbar::reloadRequested, this, &BrowserWindow::reloadCurrent);
    connect(m_toolbar, &Toolbar::stopRequested, this, &BrowserWindow::stopCurrent);
    connect(m_toolbar, &Toolbar::homeRequested, this, &BrowserWindow::goHome);
    connect(m_toolbar, &Toolbar::navigateRequested, this, [this](const QString& t) {
        const QString trimmed = t.trimmed();
        if (trimmed.isEmpty()) return;
        if (!isPrivate() && m_core->isSearchInput(trimmed)) m_core->recordSearch(trimmed);
        navigateCurrent(m_core->urlFromInput(trimmed));
    });
    connect(m_toolbar, &Toolbar::bookmarkClicked, this, &BrowserWindow::toggleBookmarkForCurrent);
    connect(m_toolbar, &Toolbar::siteClicked, this, &BrowserWindow::showSiteMenu);
    connect(m_toolbar, &Toolbar::downloadsRequested, this, &BrowserWindow::showDownloadsPanel);
    connect(m_toolbar, &Toolbar::extensionsRequested, this, &BrowserWindow::showExtensionsPanel);
    connect(m_toolbar, &Toolbar::extensionActionRequested, this, &BrowserWindow::runExtensionAction);
    connect(m_core->extensions(), &ExtensionManager::changed, this, &BrowserWindow::updatePinnedExtensions);
    updatePinnedExtensions();

    connect(m_bookmarksBar, &BookmarksBar::openRequested, this, [this](const QString& url, bool newTab) {
        const QUrl u = m_core->urlFromInput(url);
        if (newTab) addTab(u, true, false);
        else navigateCurrent(u);
    });
    connect(m_bookmarksBar, &BookmarksBar::removeRequested, this, [this](const QString& url) {
        m_core->bookmarks()->remove(url);
    });
    connect(m_bookmarksBar, &BookmarksBar::createFolderRequested, this, [this](const QString& parentId) {
        promptText(I18n::t(QStringLiteral("Новая папка закладок")), I18n::t(QStringLiteral("Новая папка")), I18n::t(QStringLiteral("Создать")),
                   [this, parentId](const QString& name) {
            m_core->bookmarks()->addFolder(name.trimmed().isEmpty() ? I18n::t(QStringLiteral("Новая папка")) : name.trimmed(), parentId);
        });
    });
    connect(m_bookmarksBar, &BookmarksBar::createSeparatorRequested, this, [this]() {
        m_core->bookmarks()->addSeparator();
    });
    connect(m_bookmarksBar, &BookmarksBar::separatorNearRequested, this, [this](const QString& refId, bool after) {
        m_core->bookmarks()->addSeparatorNear(refId, after);
    });
    connect(m_bookmarksBar, &BookmarksBar::reorderRequested, this, [this](const QString& id, const QString& parentId, const QString& beforeId) {
        m_core->bookmarks()->reorderItem(id, parentId, beforeId);
    });
    connect(m_bookmarksBar, &BookmarksBar::renameRequested, this, [this](const QString& id) {
        const Bookmark b = m_core->bookmarks()->findById(id);
        if (b.id.isEmpty() || b.type == BookmarkStore::TypeSeparator) return;
        const bool folder = b.type == BookmarkStore::TypeFolder;
        promptText(folder ? I18n::t(QStringLiteral("Переименовать папку")) : I18n::t(QStringLiteral("Переименовать закладку")),
                   folder ? b.title : (b.title.isEmpty() ? b.url : b.title),
                   I18n::t(QStringLiteral("Сохранить")), [this, id](const QString& name) {
            m_core->bookmarks()->renameItem(id, name);
        });
    });
    connect(m_bookmarksBar, &BookmarksBar::addCurrentRequested, this, [this](const QString& folderId) {
        if (!m_current) return;
        const QUrl u = m_current->url();
        if (u.scheme() != QLatin1String("http") && u.scheme() != QLatin1String("https")) return;
        QString title = m_current->title().trimmed();
        if (title.isEmpty()) title = dt::prettyUrl(u);
        m_core->bookmarks()->addBookmark(u.toString(), title, folderId);
    });
    connect(m_bookmarksBar, &BookmarksBar::moveRequested, this, [this](const QString& id, const QString& parentId) {
        m_core->bookmarks()->moveItem(id, parentId);
    });
    connect(m_bookmarksBar, &BookmarksBar::removeItemRequested, this, [this](const QString& id) {
        const Bookmark b = m_core->bookmarks()->findById(id);
        if (b.type == BookmarkStore::TypeFolder || b.type == BookmarkStore::TypeSeparator) {
            m_core->bookmarks()->removeItem(id);
        } else {
            m_core->bookmarks()->removeItem(id);
        }
    });


    connect(m_downloadBar, &DownloadBar::dismissed, this, [this]() {
        m_downloadDismissed = true;
        refreshDownloadBarVisibility();
    });
    connect(m_downloadBar, &DownloadBar::downloadsPageRequested, this, [this]() {
        openInternalPage(QStringLiteral("deeptiz://downloads"), true);
    });
}

void BrowserWindow::setupShortcuts()
{
    auto addShortcut = [this](const QString& seq, auto&& fn) {
        auto* sc = new QShortcut(QKeySequence(seq), this);
        sc->setContext(Qt::WindowShortcut);
        connect(sc, &QShortcut::activated, this, fn);
    };

    addShortcut(QStringLiteral("Ctrl+T"), [this]() { newTab(); });
    addShortcut(QStringLiteral("Ctrl+N"), [this]() { newWindow(); });
    addShortcut(QStringLiteral("Ctrl+Shift+N"), [this]() { newPrivateWindow(); });
    addShortcut(QStringLiteral("Ctrl+W"), [this]() {
        // BodycamWeb uses Ctrl/Ctrl+W-like input during gameplay: keep its tab open.
        if (m_current) {
            const QUrl u = m_current->url();
            const bool local = (u.host() == QLatin1String("127.0.0.1") || u.host() == QLatin1String("localhost")) || u.isLocalFile();
            const QString t = m_current->displayTitle();
            if (local && (u.port() == 8123 || t.contains(QStringLiteral("BODYCAM"), Qt::CaseInsensitive) || u.toString().contains(QStringLiteral("BodycamWeb")))) return;
        }
        closeCurrentTab();
    });
    addShortcut(QStringLiteral("Ctrl+Shift+W"), [this]() { close(); });
    addShortcut(QStringLiteral("Ctrl+Shift+T"), [this]() { reopenClosedTab(); });
    addShortcut(QStringLiteral("Ctrl+L"), [this]() { focusAddress(); });
    addShortcut(QStringLiteral("Ctrl+K"), [this]() { runCommandPalette(); });
    addShortcut(QStringLiteral("Ctrl+Shift+P"), [this]() { runCommandPalette(); });
    addShortcut(QStringLiteral("Alt+Ctrl+U"), [this]() { unsplitView(m_current); });
    addShortcut(QStringLiteral("F6"), [this]() { focusAddress(); });
    addShortcut(QStringLiteral("Ctrl+F"), [this]() { showFindBar(); });
    addShortcut(QStringLiteral("Ctrl+Shift+S"), [this]() { captureScreenshot(); });
    addShortcut(QStringLiteral("F12"), [this]() { openDevTools(); });
    addShortcut(QStringLiteral("Ctrl+Shift+I"), [this]() { openDevTools(); });
    addShortcut(QStringLiteral("Ctrl+U"), [this]() { viewPageSource(); });
    addShortcut(QStringLiteral("Ctrl+D"), [this]() { toggleBookmarkForCurrent(); });
    addShortcut(QStringLiteral("Ctrl+H"), [this]() { openInternalPage(QStringLiteral("deeptiz://history")); });
    addShortcut(QStringLiteral("Ctrl+Shift+H"), [this]() { openInternalPage(QStringLiteral("deeptiz://history#search")); });
    addShortcut(QStringLiteral("Ctrl+J"), [this]() { openInternalPage(QStringLiteral("deeptiz://downloads")); });
    addShortcut(QStringLiteral("Ctrl+,"), [this]() { showSettingsPanel(); });
    if (!m_private) {
        auto* passwords = new QShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+L")), this);
        passwords->setContext(Qt::WindowShortcut);
        passwords->setAutoRepeat(false);
        connect(passwords, &QShortcut::activated, this, [this]() {
            if (!m_private) showPasswordSettings();
        });
    }
    addShortcut(QStringLiteral("Ctrl+Shift+O"), [this]() { openInternalPage(QStringLiteral("deeptiz://bookmarks")); });
    addShortcut(QStringLiteral("F5"), [this]() { reloadCurrent(); });
    addShortcut(QStringLiteral("Ctrl+R"), [this]() { reloadCurrent(); });
    addShortcut(QStringLiteral("Ctrl+Shift+R"), [this]() { reloadCurrentIgnoringCache(); });
    addShortcut(QStringLiteral("F11"), [this]() { toggleFullScreen(); });
    addShortcut(QStringLiteral("Esc"), [this]() { handleEscape(); });
    addShortcut(QStringLiteral("Ctrl+Tab"), [this]() {
        if (m_tabs.size() < 2 || !m_current) return;
        const int i = m_tabs.indexOf(m_current);
        setCurrentTab(m_tabs.at((i + 1) % m_tabs.size()));
    });
    addShortcut(QStringLiteral("Ctrl+Shift+Tab"), [this]() {
        if (m_tabs.size() < 2 || !m_current) return;
        const int i = m_tabs.indexOf(m_current);
        setCurrentTab(m_tabs.at((i - 1 + m_tabs.size()) % m_tabs.size()));
    });
    addShortcut(QStringLiteral("Alt+Left"), [this]() { goBack(); });
    addShortcut(QStringLiteral("Alt+Right"), [this]() { goForward(); });
    addShortcut(QStringLiteral("Ctrl+="), [this]() { zoomIn(); });
    addShortcut(QStringLiteral("Ctrl++"), [this]() { zoomIn(); });
    addShortcut(QStringLiteral("Ctrl+-"), [this]() { zoomOut(); });
    addShortcut(QStringLiteral("Ctrl+0"), [this]() { zoomReset(); });
    addShortcut(QStringLiteral("Ctrl+Shift+B"), [this]() {
        const bool now = m_core->settings()->flag(QStringLiteral("showBookmarksBar"));
        m_core->settings()->setValue(QStringLiteral("showBookmarksBar"), !now);
    });
    addShortcut(QStringLiteral("Ctrl+Q"), [this]() {
        const QList<BrowserWindow*> windows = m_core->windows();
        for (BrowserWindow* w : windows) m_core->captureSession(w);
        m_core->settings()->saveNow();
        qApp->quit();
    });
    for (int i = 1; i <= 9; ++i) {
        addShortcut(QStringLiteral("Ctrl+%1").arg(i), [this, i]() {
            if (m_tabs.isEmpty()) return;
            const int idx = (i == 9) ? m_tabs.size() - 1 : i - 1;
            if (idx >= 0 && idx < m_tabs.size()) setCurrentTab(m_tabs.at(idx));
        });
    }
}

/* --------------------------------- theming --------------------------------- */

void BrowserWindow::applyAppearanceSettings()
{
    Settings* s = m_core->settings();
    Theme* th = m_core->theme();
    const bool compact = th->compact();
    const bool vertical = s->flag(QStringLiteral("verticalTabs"));
    const int verticalWidth = qBound(44, s->num(QStringLiteral("verticalTabsWidth"), 244), 460);
    m_sidebarWidth = verticalWidth;
    if (m_sidebar) m_sidebar->setOpacity(qBound(0, s->num(QStringLiteral("verticalTabsOpacity"), 100), 100) / 100.0);

    m_titleBar->setFixedHeight(compact ? 40 : 44);
    if (auto* lay = m_titleLayout) {
        lay->setContentsMargins(compact ? 8 : 10, 0, compact ? 6 : 8, 0);
    }
    m_logo->setFixedSize(compact ? 20 : 22, compact ? 20 : 22);
    m_logo->setPixmap(logoPixmap(compact ? 18 : 20));
    m_menuButton->setButtonSize(compact ? 30 : 32, compact ? 28 : 30);
    m_menuButton->setIconSize(compact ? 17 : 18);
    for (IconButton* b : { m_minButton, m_maxButton, m_closeButton }) {
        b->setButtonSize(compact ? 32 : 36, compact ? 28 : 32);
        b->setIconSize(compact ? 15 : 16);
    }

    if (vertical) {
        if (m_tabStrip->parentWidget() == m_titleBar) {
            m_titleLayout->removeWidget(m_tabStrip);
            m_sidebarScroll->setWidget(m_tabStrip);
        }
        m_tabStrip->setVertical(true);
        m_tabStrip->show();
        m_brandBox->setVisible(true);
        m_titleDrag->setVisible(true);
    } else {
        if (m_tabStrip->parentWidget() != m_titleBar) {
            QWidget* taken = m_sidebarScroll->takeWidget();
            if (auto* ts = qobject_cast<TabStrip*>(taken)) m_tabStrip = ts;
            const int brandIdx = m_titleLayout->indexOf(m_brandBox);
            m_titleLayout->insertWidget(brandIdx >= 0 ? brandIdx + 1 : 2, m_tabStrip, 1);
            m_tabStrip->show();
        }
        m_tabStrip->setVertical(false);
        m_brandBox->setVisible(false);
        m_titleDrag->setVisible(false);
    }
    m_privateBadge->setVisible(m_private);

    m_toolbar->setCompact(compact);
    m_bookmarksBar->setCompact(compact);
    if(m_findBar)m_findBar->setCompact(compact);
    m_downloadBar->setCompact(compact);

    m_toolbar->setHomeVisible(s->flag(QStringLiteral("showHomeButton")));
    m_toolbar->setShowFullUrl(s->flag(QStringLiteral("showFullUrl")));
    m_titleBar->update();
    m_sidebar->update();
    updateSidebarGeometry();
    applyChromeVisibility();
}

void BrowserWindow::applyBlur()
{
    if (!windowHandle()) return;
    const bool blur = m_core->theme()->blurEnabled();
#ifdef DEEPTIZ_HAVE_KF6
    KWindowEffects::enableBlurBehind(windowHandle(), blur, QRegion());
    KWindowEffects::enableBackgroundContrast(windowHandle(), blur, 0.85, 0.85, 1.0, QRegion());
#endif
#ifdef Q_OS_WIN
    // Windows 10/11: тёмная рамка и скруглённые углы DWM; на Win11 —
    // системный Mica/Acrylic backdrop, на Win10 — попытка Acrylic через
    // SetWindowCompositionAttribute. Ошибки игнорируются (остаётся матовый фон).
    HWND hwnd = reinterpret_cast<HWND>(winId());
    if (!hwnd) return;
    const BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));
    const BOOL captionColor = FALSE;
    DwmSetWindowAttribute(hwnd, 35 /* DWMWA_CAPTION_COLOR */, &captionColor, sizeof(captionColor));
    syncNativeWindowCorners();
    if (blur) {
        const DWORD backdrop = 3; // DWMSBT_TRANSIENTWINDOW (Acrylic)
        // Windows 11 22H2+: атрибут 38; на старых системах вызов безопасно игнорируется.
        DwmSetWindowAttribute(hwnd, 38 /* DWMWA_SYSTEMBACKDROP_TYPE */, &backdrop, sizeof(backdrop));
        HINSTANCE user32 = GetModuleHandleW(L"user32.dll");
        if (user32) {
            using Fn = BOOL(WINAPI*)(HWND, int, void*, DWORD);
            auto fn = reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(user32, "SetWindowCompositionAttribute")));
            if (fn) {
                struct Accent {
                    int state;
                    DWORD flags;
                    DWORD color;
                    DWORD anim;
                } accent{ 4 /* ACCENT_ENABLE_ACRYLICBLURBEHIND */, 2, 0xCC15171A, 0 };
                fn(hwnd, 19 /* WCA_ACCENT_POLICY */, &accent, sizeof(accent));
            }
        }
    }
#endif
}

void BrowserWindow::syncNativeWindowCorners()
{
#ifdef Q_OS_WIN
    if (!windowHandle()) return;
    HWND hwnd = reinterpret_cast<HWND>(winId());
    if (!hwnd) return;
    // Keep the ordinary rounded glass window, but let maximized/fullscreen
    // windows meet the compositor's square screen edges without corner churn.
    const DWORD corner = (isMaximized() || isFullScreen()) ? 1 /* DWMWCP_DONOTROUND */
                                                          : 2 /* DWMWCP_ROUND */;
    DwmSetWindowAttribute(hwnd, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &corner, sizeof(corner));
#endif
}

void BrowserWindow::applyThemeEverywhere()
{
    const ThemeColors c = m_core->theme()->colors();
    m_titleBar->update();
    m_sidebar->update();
    m_toolbar->refreshTheme();
    m_bookmarksBar->refreshTheme();
    if(m_findBar)m_findBar->refreshTheme();
    m_downloadBar->refreshTheme();
    if (m_settingsPanel) m_settingsPanel->refreshTheme();
    if (m_embeddedPrompt) m_embeddedPrompt->refreshTheme();
    styleZoomIndicator();
    if (m_splash) m_splash->update();

    m_brandLabel->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(hexCss(c.text)));
    m_privateBadge->setStyleSheet(QStringLiteral(
        "color: %1; background: rgba(255, 255, 255, 0.055); border: 1px solid %2; border-radius: 6px; padding: 2px 7px;")
                                      .arg(hexCss(c.muted), hexCss(c.border)));
    m_menuButton->setColors(c.muted, c.text);
    for (IconButton* b : { m_minButton, m_maxButton, m_closeButton }) b->setColors(c.muted, c.text);
    for (TabItem* item : m_itemToTab.keys()) item->update();
    for (BrowserTab* tab : std::as_const(m_tabs)) tab->applyTheme();
    if (m_current) {
        m_toolbar->setAddress(m_current->url(), m_core->bookmarks()->contains(m_current->url().toString()));
    }
    update();
}

void BrowserWindow::updateSidebarGeometry()
{
    if (!m_sidebar || !m_body) return;
    const int w = qMax(44, m_sidebarWidth);
    const int h = qMax(0, m_body->height());
    m_sidebar->resize(w, h);
    m_sidebar->setFixedWidth(w);
    const bool running = m_sidebarAnim && m_sidebarAnim->state() == QAbstractAnimation::Running;
    if (!running) {
        if (m_sidebarShown) m_sidebar->move(0, 0);
        else m_sidebar->move(-w, 0);
    }
    if (m_sidebarShown) m_sidebar->raise();
}

void BrowserWindow::showSidebarAnimated()
{
    if (!m_sidebar || !m_body || m_sidebarShown) return;
    m_sidebarShown = true;
    const int w = qMax(44, m_sidebarWidth);
    const int h = qMax(0, m_body->height());
    m_sidebar->setFixedWidth(w);
    m_sidebar->resize(w, h);
    if (!m_sidebar->isVisible()) m_sidebar->move(-w, 0);
    m_sidebar->show();
    m_sidebar->raise();
    if (qEnvironmentVariableIsSet("DEEPTIZ_DEBUG"))
        std::fprintf(stderr, "[DeepTiz] sidebar shown width=%d\n", w);
    const bool anim = m_core && m_core->theme() && m_core->theme()->animations();
    if (!anim || !m_sidebarAnim) {
        if (m_sidebarAnim) m_sidebarAnim->stop();
        m_sidebar->move(0, 0);
        return;
    }
    m_sidebarAnim->stop();
    m_sidebarAnim->setStartValue(QPoint(qBound(-w, m_sidebar->x(), 0), 0));
    m_sidebarAnim->setEndValue(QPoint(0, 0));
    m_sidebarAnim->start();
}

void BrowserWindow::hideSidebarAnimated()
{
    if (!m_sidebar || !m_sidebarShown) return;
    m_sidebarShown = false;
    m_sidebarHideAt = 0;
    if (qEnvironmentVariableIsSet("DEEPTIZ_DEBUG")) std::fprintf(stderr, "[DeepTiz] sidebar hidden\n");
    const int w = qMax(44, m_sidebarWidth);
    const bool anim = m_core && m_core->theme() && m_core->theme()->animations();
    if (!anim || !m_sidebarAnim) {
        if (m_sidebarAnim) m_sidebarAnim->stop();
        m_sidebar->move(-w, 0);
        m_sidebar->hide();
        return;
    }
    m_sidebarAnim->stop();
    m_sidebarAnim->setStartValue(m_sidebar->pos());
    m_sidebarAnim->setEndValue(QPoint(-w, 0));
    m_sidebarAnim->start();
}

void BrowserWindow::updateSidebarAutoHide()
{
    if (!m_sidebar || !m_body || !m_core || !m_core->settings()) return;
    if (!m_core->settings()->flag(QStringLiteral("verticalTabs"))) return;
    if (!isVisible() || isMinimized()) {
        if (m_sidebarShown) hideSidebarAnimated();
        return;
    }
    if (QApplication::activePopupWidget()) return;
    if (!isActiveWindow()) {
        if (m_sidebarShown) hideSidebarAnimated();
        return;
    }
    const QPoint local = m_body->mapFromGlobal(QCursor::pos());
    const int w = qMax(44, m_sidebarWidth);
    const bool inBody = local.x() >= 0 && local.x() <= m_body->width()
                        && local.y() >= 0 && local.y() <= m_body->height();
    const bool edge = inBody && local.x() <= 10;
    if (!m_sidebarShown) {
        if (edge) {
            m_sidebarHideAt = 0;
            showSidebarAnimated();
        }
        return;
    }
    const bool inZone = inBody && local.x() <= w + 8;
    const bool dragging = (QApplication::mouseButtons() & Qt::LeftButton) != 0;
    if (inZone || dragging) {
        m_sidebarHideAt = 0;
        return;
    }
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (m_sidebarHideAt == 0) m_sidebarHideAt = now + 260;
    else if (now >= m_sidebarHideAt) {
        m_sidebarHideAt = 0;
        hideSidebarAnimated();
    }
}

void BrowserWindow::applyChromeVisibility()
{
    if (!m_titleBar) return;
    const Settings* s = m_core->settings();
    const bool showChrome = !m_mediaFullScreen && !isFullScreen();
    m_titleBar->setVisible(showChrome);
    const bool verticalTabs = showChrome && s->flag(QStringLiteral("verticalTabs"));
    if (m_sidebar) {
        if (!verticalTabs) {
            if (m_sidebarTimer) m_sidebarTimer->stop();
            if (m_sidebarAnim) m_sidebarAnim->stop();
            m_sidebarShown = false;
            m_sidebarHideAt = 0;
            m_sidebar->hide();
        } else {
            updateSidebarGeometry();
            if (m_sidebarShown) {
                m_sidebar->show();
                m_sidebar->raise();
            }
            if (m_sidebarTimer && !m_sidebarTimer->isActive()) m_sidebarTimer->start();
        }
    }
    m_toolbar->setVisible(showChrome);
    m_bookmarksBar->setVisible(showChrome && s->flag(QStringLiteral("showBookmarksBar")));
    if(m_findBar)m_findBar->setVisible(showChrome && m_findOpen);
    m_downloadBar->setVisible(false);
    if (!showChrome && m_settingsPanel) m_settingsPanel->hide();
    if (!showChrome && m_embeddedPrompt && m_embeddedPrompt->isVisible())m_embeddedPrompt->dismiss();

    const bool handles = showChrome && !isFullScreen() && !isMaximized();
    for (QWidget* h : std::as_const(m_resizeHandles)) {
        h->setVisible(handles);
        if (handles) h->raise();
    }
}

void BrowserWindow::onLanguageChanged()
{
    if (m_settingsPanel) { m_settingsPanel->refreshTheme(); m_settingsPanel->refreshLanguage(); }
    if (m_splash) m_splash->update();
    if (m_privateBadge) m_privateBadge->setText(I18n::t(QStringLiteral("Приватное окно")));
    if (m_menuButton) m_menuButton->setToolTip(I18n::t(QStringLiteral("Меню браузера")));
    if (m_folderButton) m_folderButton->setToolTip(I18n::t(QStringLiteral("Новая папка вкладок (переместить текущую вкладку)")));
    if (m_minButton) m_minButton->setToolTip(I18n::t(QStringLiteral("Свернуть")));
    if (m_closeButton) m_closeButton->setToolTip(I18n::t(QStringLiteral("Закрыть")));
    updateMaximizeIcon();
    if (m_toolbar) { m_toolbar->retranslate(); updateDownloadsButton(); }
    if (m_bookmarksBar) m_bookmarksBar->refreshTheme();
    updateWindowTitle();
    update();
}

void BrowserWindow::onThemeChanged()
{
    applyBlur();
    applyThemeEverywhere();
    updateMaximizeIcon();
}

void BrowserWindow::onSettingsChanged(const QString& key, const QVariant& value)
{
    Q_UNUSED(value);
    if (key == QLatin1String("verticalTabs") || key == QLatin1String("verticalTabsWidth")
        || key == QLatin1String("verticalTabsOpacity") || key == QLatin1String("compactMode")
        || key == QLatin1String("showHomeButton") || key == QLatin1String("showBookmarksBar")
        || key == QLatin1String("blurEnabled") || key == QLatin1String("showFullUrl")) {
        applyAppearanceSettings();
        if (key == QLatin1String("showFullUrl")) updateChromeForCurrentTab();
        if (key == QLatin1String("blurEnabled")) applyBlur();
    }
    if (key == QLatin1String("defaultZoom")) {
        const qreal z = qBound(0.3, m_core->settings()->num(QStringLiteral("defaultZoom"), 100) / 100.0, 3.0);
        for (BrowserTab* tab : std::as_const(m_tabs)) tab->setZoomFactor(z);
    }
}

/* --------------------------------- chrome ---------------------------------- */

void BrowserWindow::updateMaximizeIcon()
{
    if (!m_maxButton) return;
    const bool max = isMaximized() || isFullScreen();
    m_maxButton->setIconName(max ? QStringLiteral("restore") : QStringLiteral("maximize"));
    m_maxButton->setToolTip(max ? I18n::t(QStringLiteral("Восстановить окно")) : I18n::t(QStringLiteral("Развернуть")));
}

void BrowserWindow::repositionResizeHandles()
{
    if (m_resizeHandles.size() != 8) return;
    const int w = width(), h = height();
    const int edge = 5, corner = 10;
    const QList<QRect> rects = {
        QRect(0, corner, edge, qMax(0, h - 2 * corner)),
        QRect(w - edge, corner, edge, qMax(0, h - 2 * corner)),
        QRect(corner, 0, qMax(0, w - 2 * corner), edge),
        QRect(corner, h - edge, qMax(0, w - 2 * corner), edge),
        QRect(0, 0, corner, corner),
        QRect(w - corner, 0, corner, corner),
        QRect(0, h - corner, corner, corner),
        QRect(w - corner, h - corner, corner, corner)
    };
    for (int i = 0; i < m_resizeHandles.size() && i < rects.size(); ++i) {
        QWidget* handle = m_resizeHandles.at(i);
        handle->setGeometry(rects.at(i));
        if (handle->isVisible()) handle->raise();
    }
}

void BrowserWindow::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);
    // The window itself stays translucent so panels and rounded corners remain glassy.
}

void BrowserWindow::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    repositionResizeHandles();
    updateSidebarGeometry();
    if (m_toast && m_toast->isVisible()) {
        m_toast->adjustSize();
        m_toast->move((width() - m_toast->width()) / 2, height() - m_toast->height() - 30);
    }
    if (m_zoomPill && m_zoomPill->isVisible()) {
        m_zoomPill->adjustSize();
        int cx = width() / 2;
        if (m_mainArea) cx = m_mainArea->mapTo(this, QPoint(m_mainArea->width() / 2, 0)).x();
        m_zoomPill->move(qBound(10, cx - m_zoomPill->width() / 2, qMax(10, width() - m_zoomPill->width() - 10)),
                         m_zoomPill->y());
    }
    if (m_settingsPanel) m_settingsPanel->syncGeometry(false);
    positionEmbeddedPrompt();
    if (m_splash) {
        m_splash->setGeometry(rect());
        m_splash->raise();
    }
}

void BrowserWindow::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    applyBlur();
    repositionResizeHandles();
    updateMaximizeIcon();
    applyChromeVisibility();
}

void BrowserWindow::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange && m_titleBar) {
        syncNativeWindowCorners();
        updateMaximizeIcon();
        applyChromeVisibility();
        repositionResizeHandles();
    }
}

void BrowserWindow::closeEvent(QCloseEvent* event)
{
    for (BrowserTab* t : std::as_const(m_tabs)) {
        const QUrl u = t ? t->url() : QUrl();
        if (u.scheme() == QLatin1String("deeptiz") && u.host() == QLatin1String("welcome")) {
            m_core->settings()->setValue(QStringLiteral("onboardingDone"), true);
        } else if (u.scheme() == QLatin1String("deeptiz") && u.host() == QLatin1String("setup")) {
            m_core->settings()->setValue(QStringLiteral("setupDone"), true);
        }
    }
    m_core->captureSession(this);
    QWidget::closeEvent(event);
}

/* ---------------------------------- tabs ----------------------------------- */

BrowserTab* BrowserWindow::addTab(const QUrl& url, bool activate, bool lazy)
{
    const QUrl target = BrowserTab::resolveTarget(m_core, url);
    auto* tab = new BrowserTab(m_core, m_context, this, target);
    m_core->registerOpenUpdates(tab);
    TabItem* item = m_tabStrip->addItem(tab->title(), tab->icon(), tab->isLoading());
    m_itemToTab.insert(item, tab);
    m_tabToItem.insert(tab, item);
    m_tabs.append(tab);

    connect(tab, &BrowserTab::viewCreated, this, [this](QWebEngineView* v) {
        if (m_viewStack && m_viewStack->indexOf(v) < 0) m_viewStack->addWidget(v);
    });
    connect(tab, &BrowserTab::titleChanged, this, [this, tab](const QString&) { onTabTitleChanged(tab); });
    connect(tab, &BrowserTab::urlChanged, this, [this, tab](const QUrl&) { onTabUrlChanged(tab); });
    connect(tab, &BrowserTab::iconChanged, this, [this, tab](const QIcon&) { onTabIconChanged(tab); });
    connect(tab, &BrowserTab::loadingChanged, this, [this, tab](bool) { onTabLoadingChanged(tab); });
    connect(tab, &BrowserTab::progressChanged, this, [this, tab](int) { onTabProgressChanged(tab); });
    connect(tab, &BrowserTab::findResult, this, [this, tab](int total, int active) { onTabFindResult(tab, total, active); });
    connect(tab, &BrowserTab::userActivated, this, [this, tab]() { activatePaneForTab(tab); });
    connect(tab, &BrowserTab::zoomStepRequested, this, [this, tab](int steps) { applyZoomStep(tab, steps); });

    if (activate) {
        tab->ensureView(true);
        setCurrentTab(tab);
    } else if (!lazy) {
        tab->ensureView(true);
        if (!m_current) setCurrentTab(tab);
    } else if (!m_current) {
        setCurrentTab(tab);
    }
    updateTabItem(tab);
    return tab;
}

bool BrowserWindow::isTabVisibleInSplit(const BrowserTab* tab) const
{
    if (!tab) return false;
    if (tab == m_current) return true;
    return m_splitRight && (tab == m_splitLeft || tab == m_splitRight);
}

bool BrowserWindow::isPopupFlowTab(const BrowserTab* tab) const
{
    if (!tab) return false;
    for (auto it = m_popupOpeners.cbegin(); it != m_popupOpeners.cend(); ++it) {
        if (!it.value().isNull() && (it.key() == tab || it.value().data() == tab)) return true;
    }
    return false;
}

void BrowserWindow::activatePaneForTab(BrowserTab* tab)
{
    if (!tab || !m_tabs.contains(tab)) return;
    if (m_current == tab) return;
    if (isSplitActive() && (tab == m_splitLeft || tab == m_splitRight)) {
        setCurrentTab(tab);
        return;
    }
    setCurrentTab(tab);
}

void BrowserWindow::updateSplitIndicators()
{
    for (BrowserTab* t : std::as_const(m_tabs)) {
        TabItem* item = m_tabToItem.value(t, nullptr);
        if (item) item->setSplit(isSplitActive() && (t == m_splitLeft || t == m_splitRight));
    }
    if (m_tabStrip) m_tabStrip->setCurrentIndex(m_tabs.indexOf(m_current));
}

void BrowserWindow::splitWithTab(BrowserTab* a, BrowserTab* b)
{
    if (!a || !b || a == b || !m_tabs.contains(a) || !m_tabs.contains(b) || !m_viewSplit) return;
    if (isSplitActive()) unsplitView();
    a->ensureView(true);
    b->ensureView(true);
    if (!a->view() || !b->view()) return;
    if (m_viewStack->indexOf(a->view()) < 0) m_viewStack->addWidget(a->view());
    m_viewStack->setCurrentWidget(a->view());

    m_splitStack = new QStackedWidget(m_viewSplit);
    m_splitStack->setAttribute(Qt::WA_TranslucentBackground, true);
    m_splitStack->setStyleSheet(QStringLiteral("QStackedWidget { background: transparent; }"));
    m_viewStack->removeWidget(b->view());
    m_splitStack->addWidget(b->view());
    m_splitStack->setCurrentWidget(b->view());
    m_viewSplit->addWidget(m_splitStack);
    m_viewSplit->setStretchFactor(0, 1);
    m_viewSplit->setStretchFactor(1, 1);
    m_splitLeft = a;
    m_splitRight = b;

    BrowserTab* prev = m_current;
    m_current = a;
    a->activate();
    b->activate();
    if (prev && prev != a && prev != b) prev->freeze();
    m_tabStrip->setCurrentIndex(m_tabs.indexOf(m_current));
    updateSplitIndicators();
    updateChromeForCurrentTab();
    if (a->view()) a->view()->setFocus(Qt::OtherFocusReason);

    // Плавное раскрытие второй панели.
    const int total = qMax(400, m_viewSplit->width());
    if (m_core->theme()->animations() && total > 100) {
        auto* anim = new QVariantAnimation(this);
        anim->setDuration(190);
        anim->setStartValue(0.68);
        anim->setEndValue(0.5);
        anim->setEasingCurve(QEasingCurve::OutCubic);
        connect(anim, &QVariantAnimation::valueChanged, this, [this, total](const QVariant& v) {
            if (!m_viewSplit || !m_splitStack) return;
            const qreal ratio = v.toReal();
            const int w = m_viewSplit->width() > 100 ? m_viewSplit->width() : total;
            const int left = qRound(w * ratio);
            m_viewSplit->setSizes({ left, qMax(1, w - left) });
        });
        anim->start(QAbstractAnimation::DeleteWhenStopped);
    } else {
        m_viewSplit->setSizes({ total / 2, total / 2 });
    }
}

void BrowserWindow::unsplitView(BrowserTab* keepCurrent)
{
    if (!isSplitActive()) return;
    BrowserTab* left = m_splitLeft;
    BrowserTab* right = m_splitRight;
    BrowserTab* target = (keepCurrent && m_tabs.contains(keepCurrent)) ? keepCurrent
                        : (m_current && m_tabs.contains(m_current) ? m_current : left);
    if (m_splitStack && right && right->view()) {
        QWidget* rv = right->view();
        m_splitStack->removeWidget(rv);
        if (m_viewStack->indexOf(rv) < 0) m_viewStack->addWidget(rv);
    }
    if (m_splitStack) {
        m_splitStack->setParent(nullptr);
        m_splitStack->deleteLater();
        m_splitStack = nullptr;
    }
    m_splitLeft = nullptr;
    m_splitRight = nullptr;
    m_current = (target && m_tabs.contains(target)) ? target : left;
    if (m_current) {
        m_current->ensureView(true);
        if (m_current->view()) {
            if (m_viewStack->indexOf(m_current->view()) < 0) m_viewStack->addWidget(m_current->view());
            m_viewStack->setCurrentWidget(m_current->view());
        }
        m_current->activate();
    }
    BrowserTab* other = (m_current == left) ? right : left;
    if (other && other != m_current && m_tabs.contains(other)) {
        QTimer::singleShot(0, other, &BrowserTab::freeze);
    }
    updateSplitIndicators();
    updateChromeForCurrentTab();
    if (m_current && m_current->view()) m_current->view()->setFocus(Qt::OtherFocusReason);
}

void BrowserWindow::setCurrentTab(BrowserTab* tab)
{
    if(tab&&m_tabs.contains(tab))tab->acknowledgeOpenUpdate();
    if (!tab || !m_tabs.contains(tab)) return;
    if(m_embeddedPrompt&&m_embeddedPrompt->isVisible()){
        auto* source=qobject_cast<BrowserTab*>(m_embeddedPrompt->scope());
        if(source&&source!=tab)m_embeddedPrompt->dismiss();
    }
    if (isSplitActive() && (tab == m_splitLeft || tab == m_splitRight)) {
        if (m_current == tab) {
            m_tabStrip->setCurrentIndex(m_tabs.indexOf(tab));
            updateChromeForCurrentTab();
            return;
        }
        m_current = tab;
        tab->ensureView(true);
        if (tab == m_splitLeft && tab->view()) {
            if (m_viewStack->indexOf(tab->view()) < 0) m_viewStack->addWidget(tab->view());
            m_viewStack->setCurrentWidget(tab->view());
        } else if (tab == m_splitRight && m_splitStack && tab->view()) {
            m_splitStack->setCurrentWidget(tab->view());
        }
        tab->activate();
        m_tabStrip->setCurrentIndex(m_tabs.indexOf(tab));
        if (m_findOpen) m_findBar->setResult(0, -1);
        updateChromeForCurrentTab();
        if (tab->view()) tab->view()->setFocus(Qt::OtherFocusReason);
        return;
    }
    if (isSplitActive()) unsplitView();
    if (m_current == tab) {
        tab->ensureView(true);
        if (tab->view()) {
            if (m_viewStack->indexOf(tab->view()) < 0) m_viewStack->addWidget(tab->view());
            m_viewStack->setCurrentWidget(tab->view());
        }
        m_tabStrip->setCurrentIndex(m_tabs.indexOf(tab));
        updateChromeForCurrentTab();
        return;
    }

    BrowserTab* prev = m_current;
    m_current = tab;
    tab->ensureView(true);
    if (tab->view()) {
        if (m_viewStack->indexOf(tab->view()) < 0) m_viewStack->addWidget(tab->view());
        m_viewStack->setCurrentWidget(tab->view());
    }
    tab->activate();
    m_tabStrip->setCurrentIndex(m_tabs.indexOf(tab));
    if (prev && prev != tab) prev->freeze();
    if (m_findOpen) m_findBar->setResult(0, -1);
    updateChromeForCurrentTab();
}

void BrowserWindow::closeTab(BrowserTab* tab)
{
    if (!tab || !m_tabs.contains(tab)) return;
    if(m_embeddedPrompt&&m_embeddedPrompt->scope()==tab)m_embeddedPrompt->dismiss();
    {
        const QUrl u = tab->url();
        if (u.scheme() == QLatin1String("deeptiz") && u.host() == QLatin1String("welcome")) {
            m_core->settings()->setValue(QStringLiteral("onboardingDone"), true);
        } else if (u.scheme() == QLatin1String("deeptiz") && u.host() == QLatin1String("setup")) {
            m_core->settings()->setValue(QStringLiteral("setupDone"), true);
        }
    }
    if (isSplitActive() && (tab == m_splitLeft || tab == m_splitRight)) {
        BrowserTab* other = (tab == m_splitLeft) ? m_splitRight : m_splitLeft;
        if (m_current == tab) m_current = other;
        unsplitView(other);
    }

    const QUrl u = tab->url();
    if (u.isValid() && !u.isEmpty()) {
        const QString s = u.toString();
        const QString scheme = u.scheme().toLower();
        const bool keep = (scheme == QLatin1String("http") || scheme == QLatin1String("https")
                           || (scheme == QLatin1String("deeptiz") && u.host() != QLatin1String("newtab")));
        if (keep) {
            m_closedUrls.removeAll(u);
            m_closedUrls.prepend(u);
            while (m_closedUrls.size() > 20) m_closedUrls.removeLast();
            Q_UNUSED(s);
        }
    }

    const QPointer<BrowserTab> popupOpener = m_popupOpeners.take(tab);
    QList<QPointer<BrowserTab>> released;
    if (popupOpener) released.append(popupOpener);
    for (auto it = m_popupOpeners.begin(); it != m_popupOpeners.end();) {
        if (it.value().isNull() || it.value().data() == tab) {
            released.append(QPointer<BrowserTab>(it.key()));
            it = m_popupOpeners.erase(it);
        } else ++it;
    }
    const int idx = m_tabs.indexOf(tab);
    const bool wasCurrent = (tab == m_current);
    TabItem* item = m_tabToItem.take(tab);
    if (item) {
        m_itemToTab.remove(item);
        m_tabStrip->removeItem(item);
    }
    m_tabs.removeAt(idx);
    if (wasCurrent) m_current = nullptr;
    delete tab;
    syncPinnedUrls();

    if (wasCurrent) {
        if (m_tabs.isEmpty()) {
            close();
            return;
        }
        BrowserTab* next = popupOpener && m_tabs.contains(popupOpener.data())
            ? popupOpener.data() : m_tabs.at(qMin(idx, m_tabs.size() - 1));
        setCurrentTab(next);
    } else if (m_current) {
        m_tabStrip->setCurrentIndex(m_tabs.indexOf(m_current));
        updateChromeForCurrentTab();
    }
    for (const auto& page : std::as_const(released)) {
        if (page && m_tabs.contains(page.data()) && !isTabVisibleInSplit(page.data())) page->freeze();
    }
}

void BrowserWindow::closeCurrentTab()
{
    if (m_current) closeTab(m_current);
}

void BrowserWindow::reopenClosedTab()
{
    if (m_closedUrls.isEmpty()) return;
    const QUrl u = m_closedUrls.takeFirst();
    addTab(u, true, false);
}

void BrowserWindow::duplicateTab(BrowserTab* tab)
{
    if (!tab) return;
    addTab(tab->url(), true, false);
}

void BrowserWindow::closeOtherTabs(BrowserTab* tab)
{
    if (!tab || !m_tabs.contains(tab)) return;
    const QList<BrowserTab*> copy = m_tabs;
    for (BrowserTab* t : copy) {
        if (t != tab && m_tabs.contains(t)) closeTab(t);
    }
    if (m_tabs.contains(tab)) setCurrentTab(tab);
}

void BrowserWindow::closeTabsToRight(BrowserTab* tab)
{
    if (!tab || !m_tabs.contains(tab)) return;
    const int idx = m_tabs.indexOf(tab);
    const QList<BrowserTab*> copy = m_tabs.mid(idx + 1);
    for (BrowserTab* t : copy) {
        if (m_tabs.contains(t)) closeTab(t);
    }
    if (m_tabs.contains(tab) && m_current != tab) setCurrentTab(tab);
}

void BrowserWindow::onTabTitleChanged(BrowserTab* tab)
{
    updateTabItem(tab);
    if (tab == m_current) updateWindowTitle();
}

void BrowserWindow::onTabUrlChanged(BrowserTab* tab)
{
    updateTabItem(tab);
    if (tab == m_current) updateChromeForCurrentTab();
}

void BrowserWindow::onTabIconChanged(BrowserTab* tab)
{
    updateTabItem(tab);
}

void BrowserWindow::onTabLoadingChanged(BrowserTab* tab)
{
    updateTabItem(tab);
    if (tab != m_current && !tab->isLoading()) {
        QTimer::singleShot(0, tab, &BrowserTab::freeze);
    }
    if (tab == m_current) {
        m_toolbar->setLoading(tab->isLoading());
        if (tab->isLoading()) m_toolbar->setProgress(tab->progress());
        updateNavigationButtons();
        if (!m_firstPageLoaded && !tab->isLoading()) {
            m_firstPageLoaded = true;
            emit firstPageLoaded();
        }
    }
}

void BrowserWindow::onTabProgressChanged(BrowserTab* tab)
{
    if (tab == m_current && m_toolbar) m_toolbar->setProgress(tab->progress());
}

void BrowserWindow::onTabFindResult(BrowserTab* tab, int total, int active)
{
    if (tab == m_current && m_findOpen) m_findBar->setResult(total, active);
}

void BrowserWindow::updateTabItem(BrowserTab* tab)
{
    TabItem* item = m_tabToItem.value(tab);
    if (!item) return;
    item->setTitle(tab->displayTitle());
    item->setIcon(tab->icon());
    item->setLoading(tab->isLoading());
    item->setSplit(isSplitActive() && (tab == m_splitLeft || tab == m_splitRight));
}

void BrowserWindow::updateWindowTitle()
{
    if (!m_current) {
        setWindowTitle(QStringLiteral("DeepTiz Browser"));
        return;
    }
    QString t = m_current->displayTitle().trimmed();
    if (t.isEmpty()) t = dt::prettyUrl(m_current->url());
    if (m_private) {
        if (t == QLatin1String("Новая вкладка")) setWindowTitle(I18n::t(QStringLiteral("Приватное окно — DeepTiz Browser")));
        else setWindowTitle(I18n::t(QStringLiteral("%1 — DeepTiz Browser (Приватное окно)")).arg(t));
    } else {
        setWindowTitle(QStringLiteral("%1 — DeepTiz Browser").arg(t));
    }
}

void BrowserWindow::updateNavigationButtons()
{
    if (!m_toolbar || !m_current) {
        if (m_toolbar) {
            m_toolbar->setCanGoBack(false);
            m_toolbar->setCanGoForward(false);
        }
        return;
    }
    m_toolbar->setCanGoBack(m_current->canGoBack());
    m_toolbar->setCanGoForward(m_current->canGoForward());
}

void BrowserWindow::updateChromeForCurrentTab()
{
    if (!m_toolbar) return;
    if (!m_current) {
        m_toolbar->setAddress(QUrl(), false);
        m_toolbar->setLoading(false);
        m_toolbar->setCanGoBack(false);
        m_toolbar->setCanGoForward(false);
        updateWindowTitle();
        return;
    }
    BrowserTab* t = m_current;
    const QUrl u = t->url();
    m_toolbar->setAddress(u, m_core->bookmarks()->contains(u.toString()));
    m_toolbar->setLoading(t->isLoading());
    if (t->isLoading()) m_toolbar->setProgress(t->progress());
    m_toolbar->setCanGoBack(t->canGoBack());
    m_toolbar->setCanGoForward(t->canGoForward());
    updateWindowTitle();
}

void BrowserWindow::refreshBookmarkUi()
{
    if (m_bookmarksBar) m_bookmarksBar->setBookmarks(m_core->bookmarks()->all());
    updateAddressSuggestions();
    if (m_toolbar && m_current) {
        m_toolbar->setAddress(m_current->url(), m_core->bookmarks()->contains(m_current->url().toString()));
    }
    applyChromeVisibility();
}

void BrowserWindow::setTabPinned(BrowserTab* tab, bool pinned)
{
    if (!tab || !m_tabStrip) return;
    TabItem* item = m_tabToItem.value(tab, nullptr);
    if (!item) return;
    if (pinned && m_tabStrip->folderOf(item)) m_tabStrip->setItemFolder(item, nullptr);
    m_tabStrip->setItemPinned(item, pinned);
    m_tabStrip->setCurrentIndex(m_tabs.indexOf(m_current));
    updateTabItem(tab);
    syncPinnedUrls();
}

bool BrowserWindow::isTabPinned(BrowserTab* tab) const
{
    if (!tab || !m_tabStrip) return false;
    TabItem* item = m_tabToItem.value(tab, nullptr);
    return item && m_tabStrip->isItemPinned(item);
}

void BrowserWindow::syncPinnedUrls()
{
    if (m_private || !m_tabStrip) return;
    QStringList urls;
    for (BrowserTab* t : std::as_const(m_tabs)) {
        if (!t || !isTabPinned(t)) continue;
        const QUrl u = t->url();
        if (u.scheme() == QLatin1String("http") || u.scheme() == QLatin1String("https")) {
            const QString us = u.toString();
            if (!urls.contains(us)) urls.append(us);
        }
    }
    const QStringList current = m_core->settings()->list(QStringLiteral("pinnedUrls"));
    if (current == urls) return;
    QVariantList list;
    for (const QString& u : urls) list.append(u);
    m_core->settings()->setValue(QStringLiteral("pinnedUrls"), list);
}

void BrowserWindow::refreshDownloadBarVisibility()
{
    // Нижняя панель загрузок больше не используется: прогресс показывается
    // на кнопке загрузок, а список — в панели в духе Firefox.
    if (m_downloadBar) m_downloadBar->setVisible(false);
}

void BrowserWindow::showDownloadsPanel()
{
    if (!m_toolbar) return;
    if (!m_downloadsPanel) {
        m_downloadsPanel = new DownloadsPanel(m_core->theme(), m_core->downloads(), this);
        connect(m_downloadsPanel, &DownloadsPanel::downloadsPageRequested, this, [this]() {
            openInternalPage(QStringLiteral("deeptiz://downloads"), true);
        });
        connect(m_downloadsPanel, &DownloadsPanel::openDownloadsFolderRequested, this, [this]() {
            m_core->downloads()->openDownloadsFolder();
        });
    }
    if (m_downloadsPanel->isVisible() && !m_downloadsPanel->isClosing()) {
        m_downloadsPanel->closeAnimated();
        return;
    }
    m_downloadsPanel->popupAt(m_toolbar->downloadsButton());
}

void BrowserWindow::positionEmbeddedPrompt()
{
    if(!m_embeddedPrompt || !m_embeddedPrompt->isVisible())return;
    const int top=m_toolbar&&m_toolbar->isVisible()
        ?m_toolbar->mapTo(this,QPoint(0,m_toolbar->height())).y()+9
        :(m_body?m_body->mapTo(this,QPoint(0,0)).y()+9:12);
    m_embeddedPrompt->reposition(top);
}

void BrowserWindow::showEmbeddedPrompt(const EmbeddedPrompt& request,QObject* scope,
                                       std::function<void(bool,const QString&)> callback)
{
    if(!isVisible()||isMinimized()||m_mediaFullScreen||isFullScreen()){
        if(callback)callback(false,QString());return;
    }
    if(!m_embeddedPrompt)m_embeddedPrompt=new BrowserPromptPanel(m_core,this);
    m_embeddedPrompt->present(request,scope,std::move(callback));
    positionEmbeddedPrompt();
}

void BrowserWindow::offerPasswordSave(const dt::SavedLogin& login,BrowserTab* source)
{
    auto* vault=m_core->passwords();
    if(m_private||!vault->enabled()||!dt::validLogin(login)||vault->isSavedLogin(login))return;
    if(source&&!isTabVisibleInSplit(source))return;
    EmbeddedPrompt prompt;
    prompt.title=vault->hasSavedAccount(login.origin,login.user)
        ?I18n::t(QStringLiteral("Обновить сохранённый пароль?"))
        :I18n::t(QStringLiteral("Сохранить логин и пароль?"));
    prompt.origin=login.origin;prompt.account=login.user;prompt.passwordMask=true;
    prompt.detail=I18n::t(QStringLiteral("Хранится только в защищённом хранилище вашего устройства."));
    prompt.primary=I18n::t(QStringLiteral("Сохранить"));
    prompt.secondary=I18n::t(QStringLiteral("Не сейчас"));
    const QPointer<BrowserWindow> guard(this);
    showEmbeddedPrompt(prompt,source,[guard,login](bool accepted,const QString&){
        if(!guard||!accepted||guard->isPrivate())return;
        guard->m_core->passwords()->saveLogin(login,[guard](bool saved){
            if(!guard)return;
            guard->showToast(saved?I18n::t(QStringLiteral("Пароль сохранён")):
                I18n::t(QStringLiteral("Не удалось сохранить пароль. Проверьте системное хранилище.")));
        });
    });
}

void BrowserWindow::showPasswordSettings()
{
    if (!m_private) showSettingsPanel(QStringLiteral("passwords"));
}

void BrowserWindow::showSettingsPanel(const QString& section)
{
    if (!m_body) return;
    if(m_embeddedPrompt&&m_embeddedPrompt->isVisible())m_embeddedPrompt->dismiss();
    if (!m_settingsPanel) m_settingsPanel = new SettingsPanel(m_core, this, m_body);
    if (!section.isEmpty()) {
        m_settingsPanel->open(section);
        return;
    }
    if (m_settingsPanel->isVisible() && !m_settingsPanel->isClosing()) {
        m_settingsPanel->closeAnimated();
        return;
    }
    m_settingsPanel->open();
}


void BrowserWindow::updatePinnedExtensions()
{
    if (!m_toolbar || !m_core || !m_core->extensions()) return;
    if (!m_core->extensions()->isLoaded()) return;
    QList<QPair<QString, QIcon>> pinned;
    const QVariantList list = m_core->extensions()->list();
    for (const QVariant& v : list) {
        const QVariantMap e = v.toMap();
        if (!e.value(QStringLiteral("pinned")).toBool() || !e.value(QStringLiteral("enabled")).toBool()) continue;
        QIcon icon;
        const QString dataUrl = e.value(QStringLiteral("iconDataUrl")).toString();
        const int comma = dataUrl.indexOf(QLatin1Char(','));
        if (comma > 0) {
            const QByteArray bytes = QByteArray::fromBase64(dataUrl.mid(comma + 1).toLatin1());
            QPixmap pm;
            if (pm.loadFromData(bytes)) {
                QPixmap scaled = pm.scaled(36, 36, Qt::KeepAspectRatio, Qt::SmoothTransformation);
                scaled.setDevicePixelRatio(2.0);
                icon.addPixmap(scaled);
            }
        }
        if (icon.isNull()) {
            const ThemeColors c = m_core->theme()->colors();
            icon.addPixmap(Icons::pixmap(QStringLiteral("puzzle"), 18, c.muted));
        }
        pinned.append(qMakePair(e.value(QStringLiteral("id")).toString(), icon));
    }
    m_toolbar->setPinnedExtensions(pinned);
    if (m_extensionsPanel) m_extensionsPanel->refresh();
}

void BrowserWindow::runExtensionAction(const QString& id)
{
    if (!m_core || !m_core->extensions()) return;
    m_core->extensions()->ensureLoaded();
    QVariantMap info;
    const QVariantList list = m_core->extensions()->list();
    for (const QVariant& v : list) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() == id) { info = m; break; }
    }
    if (info.isEmpty()) return;
    if (!info.value(QStringLiteral("enabled")).toBool()) { showSettingsPanel(QStringLiteral("extensions")); return; }
    QString title = info.value(QStringLiteral("actionTitle")).toString();
    if (title.isEmpty()) title = info.value(QStringLiteral("name")).toString();
    const QString popup = info.value(QStringLiteral("popupPath")).toString();
    const QString options = info.value(QStringLiteral("optionsPath")).toString();
    QWidget* anchor = m_toolbar ? m_toolbar->extensionsButton() : nullptr;
    if (!popup.isEmpty()) { openExtensionPage(id, popup, title, false, anchor); return; }
    if (!options.isEmpty()) { openExtensionPage(id, options, title, true, anchor); return; }
    showSettingsPanel(QStringLiteral("extensions"));
}

void BrowserWindow::openExtensionPage(const QString& id, const QString& page, const QString& title, bool options, QWidget* anchor)
{
    // Private mode never grants installed extensions access to this window.
    if (m_private) { showToast(I18n::t(QStringLiteral("Расширения недоступны в приватном окне"))); return; }
    if (!m_core || !m_core->extensions() || id.isEmpty() || page.isEmpty()) return;
    if (m_extensionsPanel) m_extensionsPanel->hide();
    if (m_extensionPopup) {
        m_extensionPopup->close();
        m_extensionPopup->deleteLater();
        m_extensionPopup = nullptr;
    }
    ExtensionPopup* popup = new ExtensionPopup(m_core, this);
    m_extensionPopup = popup;
    connect(popup, &QObject::destroyed, this, [this, popup]() { if (m_extensionPopup == popup) m_extensionPopup = nullptr; });
    popup->openPage(id, page, title, anchor ? anchor : (m_toolbar ? m_toolbar->extensionsButton() : nullptr), options);
}

void BrowserWindow::showExtensionsPanel()
{
    if (!m_toolbar || !m_core || !m_core->extensions()) return;
    m_core->extensions()->ensureLoaded();
    if (!m_extensionsPanel) {
        m_extensionsPanel = new ExtensionsPanel(m_core, this);
        connect(m_extensionsPanel, &ExtensionsPanel::extensionActionRequested, this,
                [this](const QString& id, const QString& page, const QString& title, bool options) {
                    openExtensionPage(id, page, title, options, m_toolbar ? m_toolbar->extensionsButton() : nullptr);
                });
        connect(m_extensionsPanel, &ExtensionsPanel::manageRequested, this, [this]() {
            showSettingsPanel(QStringLiteral("extensions"));
        });
        connect(m_extensionsPanel, &ExtensionsPanel::installFileRequested, this, &BrowserWindow::installExtensionFromFileDialog);
    }
    if (m_extensionsPanel->isVisible()) { m_extensionsPanel->hide(); return; }
    m_extensionsPanel->popupAt(m_toolbar->extensionsButton());
}

void BrowserWindow::installExtensionFromFileDialog()
{
    if (!m_core || !m_core->extensions()) return;
    m_core->extensions()->ensureLoaded();
    const QString path = QFileDialog::getOpenFileName(this, I18n::t(QStringLiteral("Установить расширение")),
                                                      QDir::homePath(),
                                                      QStringLiteral("Extensions (*.crx *.zip);;All files (*)"));
    if (path.isEmpty()) return;
    const QVariantMap res = m_core->extensions()->installFromFile(path);
    if (!res.value(QStringLiteral("ok")).toBool()) {
        QMessageBox::warning(this, I18n::t(QStringLiteral("Установить расширение")),
                             res.value(QStringLiteral("error")).toString());
        return;
    }
    QString msg = I18n::t(QStringLiteral("Расширение установлено")) + QStringLiteral(": ")
                  + res.value(QStringLiteral("name")).toString();
    const QStringList unsupported = res.value(QStringLiteral("unsupported")).toStringList();
    if (!unsupported.isEmpty()) {
        msg += QStringLiteral("\n\n") + I18n::t(QStringLiteral("Не поддерживается"))
               + QStringLiteral(": ") + unsupported.join(QStringLiteral(", "));
    }
    QMessageBox::information(this, I18n::t(QStringLiteral("Установить расширение")), msg);
    updatePinnedExtensions();
    if (m_extensionsPanel) m_extensionsPanel->refresh();
}

void BrowserWindow::closeSettingsPanel()
{
    if (m_settingsPanel && m_settingsPanel->isVisible()) m_settingsPanel->closeAnimated();
}

bool BrowserWindow::isSettingsPanelOpen() const
{
    return m_settingsPanel && m_settingsPanel->isVisible();
}

void BrowserWindow::updateFontPanel(const QString& js)
{
    if (m_settingsPanel) m_settingsPanel->applyFontUpdate(js);
}

void BrowserWindow::updateTypingPanel(const QString& js)
{
    if (m_settingsPanel) m_settingsPanel->applyTypingUpdate(js);
}

void BrowserWindow::updateDownloadsButton()
{
    if (!m_toolbar || !m_core->downloads()) return;
    int active = 0;
    qreal progress = 0.0;
    for (const DownloadItem& d : m_core->downloads()->items()) {
        if (d.state == QWebEngineDownloadRequest::DownloadRequested
            || d.state == QWebEngineDownloadRequest::DownloadInProgress) {
            ++active;
            const qreal p = d.total > 0 ? qBound(0.0, static_cast<qreal>(d.received) / static_cast<qreal>(d.total), 1.0) : 0.0;
            if (p > progress) progress = p;
        }
    }
    m_toolbar->setDownloadsProgress(active, progress);
}

void BrowserWindow::updateAddressSuggestions()
{
    if (!m_toolbar || !m_core) return;
    QStringList items;
    QSet<QString> seen;
    auto addItem = [&](const QString& s) {
        const QString t = s.trimmed();
        if (t.isEmpty() || seen.contains(t) || items.size() >= 300) return;
        seen.insert(t);
        items << t;
    };
    for (const Bookmark& b : m_core->bookmarks()->all()) {
        if (b.type != BookmarkStore::TypeBookmark || b.url.isEmpty()) continue;
        if (!b.title.trimmed().isEmpty()) addItem(b.title.trimmed());
        addItem(b.url);
    }
    const QList<SearchEntry> searches = m_core->searchHistory()->search(QString(), 100);
    for (const SearchEntry& sh : searches) addItem(sh.query);
    const QList<HistoryEntry> hist = m_core->history()->search(QString(), 200);
    for (const HistoryEntry& h : hist) {
        if (!h.title.trimmed().isEmpty()) addItem(h.title.trimmed());
        addItem(h.url);
    }
    m_toolbar->setAddressSuggestions(items);
}

/* ----------------------------- command palette ----------------------------- */

void BrowserWindow::runCommandPalette()
{
    if (QApplication::activeModalWidget() && QApplication::activeModalWidget() != this) return;
    CommandPalette palette(m_core->theme(), this);
    const ThemeColors c = m_core->theme()->colors();
    QList<PaletteEntry> entries;

    // Открытые вкладки
    for (BrowserTab* tab : std::as_const(m_tabs)) {
        if (!tab) continue;
        QPointer<BrowserTab> ptr(tab);
        PaletteEntry e;
        e.kind = QStringLiteral("tab");
        QString title = tab->displayTitle().trimmed();
        if (title.isEmpty()) title = dt::prettyUrl(tab->url());
        e.title = title;
        const QUrl u = tab->url();
        e.subtitle = (u.scheme() == QLatin1String("deeptiz") ? QStringLiteral("deeptiz://") : dt::prettyUrl(u))
                     + (tab == m_current ? I18n::t(QStringLiteral("  ·  активная")) : QString());
        e.searchText = u.toString() + I18n::t(QStringLiteral(" вкладка tab"));
        QIcon icon = tab->icon();
        if (icon.isNull()) icon = Icons::icon(QStringLiteral("globe"), c.muted, c.text);
        e.icon = icon;
        e.action = [this, ptr]() {
            if (ptr && m_tabs.contains(ptr)) setCurrentTab(ptr);
        };
        entries.append(e);
    }

    // Действия браузера
    auto addAction = [&](const QString& iconName, const QString& title, const QString& subtitle,
                         const QString& keywords, std::function<void()> fn) {
        PaletteEntry e;
        e.kind = QStringLiteral("action");
        e.title = title;
        e.subtitle = subtitle;
        e.searchText = keywords + I18n::t(QStringLiteral(" действие команда"));
        e.icon = Icons::icon(iconName, c.muted, c.text);
        e.action = std::move(fn);
        entries.append(e);
    };
    addAction(QStringLiteral("plus"), I18n::t(QStringLiteral("Новая вкладка")), QStringLiteral("Ctrl+T"), I18n::t(QStringLiteral("new tab создать")),
              [this]() { newTab(); });
    addAction(QStringLiteral("web"), I18n::t(QStringLiteral("Новое окно")), QStringLiteral("Ctrl+N"), I18n::t(QStringLiteral("window окно")),
              [this]() { newWindow(); });
    addAction(QStringLiteral("shield"), I18n::t(QStringLiteral("Новое приватное окно")), QStringLiteral("Ctrl+Shift+N"), I18n::t(QStringLiteral("private приватное")),
              [this]() { newPrivateWindow(); });
    addAction(QStringLiteral("search"), I18n::t(QStringLiteral("Найти на странице")), QStringLiteral("Ctrl+F"), I18n::t(QStringLiteral("find поиск страница")),
              [this]() { showFindBar(); });
    addAction(QStringLiteral("download"), I18n::t(QStringLiteral("Скриншот страницы")), QStringLiteral("Ctrl+Shift+S"), I18n::t(QStringLiteral("screenshot скриншот снимок")),
              [this]() { captureScreenshot(); });
    addAction(QStringLiteral("download"), I18n::t(QStringLiteral("Сохранить страницу в PDF…")), QString(), I18n::t(QStringLiteral("pdf print печать сохранить")),
              [this]() { savePageAsPdf(); });
    addAction(QStringLiteral("code"), I18n::t(QStringLiteral("Исходный код страницы")), QStringLiteral("Ctrl+U"), I18n::t(QStringLiteral("source код исходник view-source")),
              [this]() { viewPageSource(); });
    addAction(QStringLiteral("code"), I18n::t(QStringLiteral("Инструменты разработчика")), QStringLiteral("F12"), I18n::t(QStringLiteral("devtools консоль отладка разработчик")),
              [this]() { openDevTools(); });
    if (!m_private) addAction(QStringLiteral("lock"), I18n::t(QStringLiteral("Пароли и логины")), QStringLiteral("Ctrl+Shift+L"),
              QStringLiteral("password passwords login logins пароль пароли логин логины"),
              [this]() { if (!m_private) showPasswordSettings(); });
    addAction(QStringLiteral("settings"), I18n::t(QStringLiteral("Настройки")), QStringLiteral("Ctrl+,"), I18n::t(QStringLiteral("settings настройки")),
              [this]() { showSettingsPanel(); });
    addAction(QStringLiteral("clock"), I18n::t(QStringLiteral("История")), QStringLiteral("Ctrl+H"), I18n::t(QStringLiteral("history история")),
              [this]() { openInternalPage(QStringLiteral("deeptiz://history")); });
    addAction(QStringLiteral("bookmark"), I18n::t(QStringLiteral("Закладки")), QStringLiteral("Ctrl+Shift+O"), I18n::t(QStringLiteral("bookmarks закладки")),
              [this]() { openInternalPage(QStringLiteral("deeptiz://bookmarks")); });
    addAction(QStringLiteral("download"), I18n::t(QStringLiteral("Загрузки")), QStringLiteral("Ctrl+J"), I18n::t(QStringLiteral("downloads загрузки")),
              [this]() { openInternalPage(QStringLiteral("deeptiz://downloads")); });
    addAction(QStringLiteral("rotate-cw"), I18n::t(QStringLiteral("Перезагрузить страницу")), QStringLiteral("Ctrl+R"), I18n::t(QStringLiteral("reload обновить")),
              [this]() { reloadCurrent(); });
    addAction(QStringLiteral("arrow-left"), I18n::t(QStringLiteral("Назад")), QStringLiteral("Alt+Left"), I18n::t(QStringLiteral("back назад")),
              [this]() { goBack(); });
    addAction(QStringLiteral("arrow-right"), I18n::t(QStringLiteral("Вперёд")), QStringLiteral("Alt+Right"), I18n::t(QStringLiteral("forward вперёд")),
              [this]() { goForward(); });
    addAction(QStringLiteral("history"), I18n::t(QStringLiteral("Открыть закрытую вкладку")), QStringLiteral("Ctrl+Shift+T"), I18n::t(QStringLiteral("reopen закрытая")),
              [this]() { reopenClosedTab(); });
    addAction(QStringLiteral("star"), I18n::t(QStringLiteral("Добавить/убрать закладку")), QStringLiteral("Ctrl+D"), I18n::t(QStringLiteral("bookmark закладка")),
              [this]() { toggleBookmarkForCurrent(); });
    addAction(QStringLiteral("pin"), I18n::t(QStringLiteral("Закрепить / открепить текущую вкладку")), QStringLiteral("Essentials"), I18n::t(QStringLiteral("pin pinned закрепить вкладка")),
              [this]() { if (m_current) setTabPinned(m_current, !isTabPinned(m_current)); });
    addAction(QStringLiteral("copy"), I18n::t(QStringLiteral("Копировать адрес как Markdown")), QStringLiteral("Alt+Ctrl+C"), I18n::t(QStringLiteral("markdown copy url ссылка")),
              [this]() {
        if (!m_current) return;
        const QString url = m_current->url().toString();
        QString title = m_current->displayTitle().trimmed();
        if (title.isEmpty()) title = url;
        QApplication::clipboard()->setText(QStringLiteral("[%1](%2)").arg(title, url));
        showToast(I18n::t(QStringLiteral("Адрес скопирован как Markdown")));
    });
    addAction(QStringLiteral("plus"), I18n::t(QStringLiteral("Увеличить масштаб")), QStringLiteral("Ctrl+="), I18n::t(QStringLiteral("zoom in масштаб")),
              [this]() { zoomIn(); });
    addAction(QStringLiteral("restore"), I18n::t(QStringLiteral("Сбросить масштаб")), QStringLiteral("Ctrl+0"), I18n::t(QStringLiteral("zoom reset масштаб")),
              [this]() { zoomReset(); });
    addAction(QStringLiteral("x-circle"), I18n::t(QStringLiteral("Уменьшить масштаб")), QStringLiteral("Ctrl+-"), I18n::t(QStringLiteral("zoom out масштаб")),
              [this]() { zoomOut(); });
    if (isSplitActive()) {
        addAction(QStringLiteral("x-circle"), I18n::t(QStringLiteral("Закрыть разделённый режим")), QStringLiteral("Alt+Ctrl+U"), I18n::t(QStringLiteral("split разделить")),
                  [this]() { unsplitView(m_current); });
    } else if (m_current && m_tabs.size() > 1) {
        const int curIdx = m_tabs.indexOf(m_current);
        BrowserTab* other = m_tabs.at((curIdx + 1) % m_tabs.size());
        if (other && other != m_current) {
            QPointer<BrowserTab> a(m_current), b(other);
            addAction(QStringLiteral("external"), I18n::t(QStringLiteral("Разделить экран с «%1»")).arg(
                          other->displayTitle().trimmed().isEmpty() ? dt::prettyUrl(other->url()) : other->displayTitle().trimmed()),
                      QStringLiteral("Split View"), I18n::t(QStringLiteral("split разделить экран side by side")),
                      [this, a, b]() { if (a && b && m_tabs.contains(a) && m_tabs.contains(b)) splitWithTab(a, b); });
        }
    }
    addAction(QStringLiteral("exit"), I18n::t(QStringLiteral("Выход")), QStringLiteral("Ctrl+Q"), I18n::t(QStringLiteral("quit выход")),
              [this]() {
        const QList<BrowserWindow*> windows = m_core->windows();
        for (BrowserWindow* w : windows) m_core->captureSession(w);
        m_core->settings()->saveNow();
        qApp->quit();
    });

    // Закладки
    const QList<Bookmark> bookmarks = m_core->bookmarks()->all();
    for (const Bookmark& b : bookmarks) {
        if (b.type != BookmarkStore::TypeBookmark || b.url.isEmpty()) continue;
        PaletteEntry e;
        e.kind = QStringLiteral("bookmark");
        e.title = b.title.trimmed().isEmpty() ? b.url : b.title.trimmed();
        e.subtitle = b.url;
        e.searchText = b.url + I18n::t(QStringLiteral(" закладка bookmark"));
        QIcon fav = m_core->faviconForUrl(b.url);
        e.icon = fav.isNull() ? Icons::icon(QStringLiteral("star"), c.muted, c.text) : fav;
        const QString url = b.url;
        e.action = [this, url]() { addTab(QUrl(url), true, false); };
        entries.append(e);
    }
    // История поисковых запросов
    const QList<SearchEntry> searches = m_core->searchHistory()->search(QString(), 100);
    for (const SearchEntry& sh : searches) {
        if (sh.query.isEmpty()) continue;
        PaletteEntry e;
        e.kind = QStringLiteral("searchHistory");
        e.title = sh.query;
        e.subtitle = sh.engine == QLatin1String("yandex") ? QStringLiteral("Яндекс") : QStringLiteral("Google");
        e.searchText = sh.query + I18n::t(QStringLiteral(" поиск search"));
        e.icon = Icons::icon(QStringLiteral("search"), c.muted, c.text);
        const QString q = sh.query;
        e.action = [this, q]() { addTab(QUrl(m_core->searchUrl(q)), true, false); };
        entries.append(e);
    }
    // История (последние записи)
    const QList<HistoryEntry> history = m_core->history()->search(QString(), 200);
    for (const HistoryEntry& h : history) {
        if (h.url.isEmpty()) continue;
        PaletteEntry e;
        e.kind = QStringLiteral("history");
        e.title = h.title.trimmed().isEmpty() ? h.url : h.title.trimmed();
        e.subtitle = h.url;
        e.searchText = h.url + I18n::t(QStringLiteral(" история history"));
        e.icon = Icons::icon(QStringLiteral("history"), c.muted, c.text);
        const QString url = h.url;
        e.action = [this, url]() { addTab(QUrl(url), true, false); };
        entries.append(e);
    }

    palette.setEntries(entries);
    palette.setQueryHandler([this](const QString& raw) {
        QList<PaletteEntry> out;
        const ThemeColors cc = m_core->theme()->colors();
        const QString q = raw.trimmed();
        if (q.isEmpty()) return out;
        const bool hasSpace = q.contains(QLatin1Char(' '));
        const bool explicitScheme = q.contains(QStringLiteral("://")) || q.startsWith(QStringLiteral("deeptiz:"));
        const bool domainLike = !hasSpace && q.contains(QLatin1Char('.')) && !q.startsWith(QLatin1Char('.'));
        if (explicitScheme || domainLike) {
            const QUrl u = m_core->urlFromInput(q);
            if (u.isValid() && !u.isEmpty()) {
                PaletteEntry e;
                e.kind = QStringLiteral("open");
                e.title = I18n::t(QStringLiteral("Открыть %1")).arg(q);
                e.subtitle = u.toString();
                e.searchText = q;
                e.icon = Icons::icon(QStringLiteral("globe"), cc.muted, cc.text);
                const QUrl target = u;
                e.action = [this, target]() { addTab(target, true, false); };
                out.append(e);
            }
        }
        const QString engine = m_core->settings()->str(QStringLiteral("searchEngine"));
        const bool google = engine == QLatin1String("google");
        auto addSearch = [&](const QString& name, bool isGoogle) {
            PaletteEntry e;
            e.kind = QStringLiteral("search");
            e.title = I18n::t(QStringLiteral("Найти «%1» в %2")).arg(q, name);
            e.subtitle = m_core->searchUrl(q);
            e.searchText = q;
            e.icon = Icons::icon(QStringLiteral("search"), cc.muted, cc.text);
            const QString url = (isGoogle ? QStringLiteral("https://www.google.com/search?q=") : QStringLiteral("https://yandex.ru/search/?text="))
                                + QString::fromLatin1(QUrl::toPercentEncoding(q));
            e.action = [this, url]() { addTab(QUrl(url), true, false); };
            out.append(e);
        };
        addSearch(google ? QStringLiteral("Google") : I18n::t(QStringLiteral("Яндексе")), google);
        addSearch(google ? I18n::t(QStringLiteral("Яндексе")) : QStringLiteral("Google"), !google);
        return out;
    });

    if (palette.execAnimated() == QDialog::Accepted) {
        auto action = palette.takeAction();
        if (action) action();
    }
}

/* --------------------------- инструменты страницы -------------------------- */

void BrowserWindow::showToast(const QString& text)
{
    if (!m_toast) {
        m_toast = new QLabel(this);
        m_toast->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        m_toast->setAlignment(Qt::AlignCenter);
        QFont f = m_toast->font();
        f.setPixelSize(12);
        f.setWeight(QFont::Medium);
        m_toast->setFont(f);
        m_toastFx = new QGraphicsOpacityEffect(m_toast);
        m_toast->setGraphicsEffect(m_toastFx);
        m_toastTimer = new QTimer(this);
        m_toastTimer->setSingleShot(true);
        connect(m_toastTimer, &QTimer::timeout, this, [this]() {
            if (!m_toast || !m_toastFx) return;
            auto* anim = new QPropertyAnimation(m_toastFx, "opacity", this);
            anim->setDuration(280);
            anim->setStartValue(m_toastFx->opacity());
            anim->setEndValue(0.0);
            anim->setEasingCurve(QEasingCurve::OutCubic);
            connect(anim, &QPropertyAnimation::finished, this, [this]() {
                if (m_toast) m_toast->hide();
            });
            anim->start(QAbstractAnimation::DeleteWhenStopped);
        });
    }
    const ThemeColors c = m_core->theme()->colors();
    m_toast->setStyleSheet(QStringLiteral(
        "QLabel { background: rgba(%1,%2,%3,240); color: %4; border: 1px solid rgba(235,235,240,0.18);"
        " border-radius: 11px; padding: 8px 16px; }")
        .arg(c.surfaceAlt.red()).arg(c.surfaceAlt.green()).arg(c.surfaceAlt.blue()).arg(c.text.name()));
    m_toast->setText(text);
    m_toast->adjustSize();
    m_toast->move((width() - m_toast->width()) / 2, height() - m_toast->height() - 30);
    m_toast->show();
    m_toast->raise();
    if (m_toastFx) {
        m_toastFx->setOpacity(0.0);
        auto* anim = new QPropertyAnimation(m_toastFx, "opacity", this);
        anim->setDuration(160);
        anim->setStartValue(0.0);
        anim->setEndValue(1.0);
        anim->setEasingCurve(QEasingCurve::OutCubic);
        anim->start(QAbstractAnimation::DeleteWhenStopped);
    }
    if (m_toastTimer) m_toastTimer->start(2400);
}

void BrowserWindow::captureScreenshot()
{
    if (!m_current || !m_current->view()) {
        showToast(I18n::t(QStringLiteral("Нет активной страницы для скриншота")));
        return;
    }
    const QPixmap pm = m_current->view()->grab();
    if (pm.isNull()) {
        showToast(I18n::t(QStringLiteral("Не удалось сделать скриншот")));
        return;
    }
    QString dir = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    if (dir.isEmpty()) dir = QDir::homePath();
    dir += QStringLiteral("/Screenshots");
    if (!QDir().mkpath(dir)) dir = QDir::homePath();
    const QString name = QStringLiteral("deeptiz-%1.png")
                             .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd_HH-mm-ss")));
    const QString path = dt::uniquePath(dir, name);
    if (pm.save(path, "PNG")) showToast(I18n::t(QStringLiteral("Скриншот сохранён: %1")).arg(QFileInfo(path).fileName()));
    else showToast(I18n::t(QStringLiteral("Не удалось сохранить скриншот")));
}

void BrowserWindow::savePageAsPdf()
{
    if (!m_current || !m_current->page()) {
        showToast(I18n::t(QStringLiteral("Нет активной страницы")));
        return;
    }
    QString dir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    if (dir.isEmpty()) dir = QDir::homePath();
    QString base = m_current->displayTitle().trimmed();
    if (base.isEmpty()) base = m_current->url().host();
    if (base.isEmpty()) base = QStringLiteral("page");
    base.replace(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|]+")), QStringLiteral("_"));
    if (base.size() > 70) base = base.left(70);
    const QString path = QFileDialog::getSaveFileName(
        this, I18n::t(QStringLiteral("Сохранить страницу в PDF")), QDir(dir).filePath(base + QStringLiteral(".pdf")),
        QStringLiteral("PDF (*.pdf)"), nullptr, QFileDialog::DontUseNativeDialog);
    if (path.trimmed().isEmpty()) return;
    QString outPath = path;
    if (!outPath.endsWith(QStringLiteral(".pdf"), Qt::CaseInsensitive)) outPath += QStringLiteral(".pdf");
    QPointer<BrowserWindow> self(this);
    QWebEnginePage* page = m_current->page();
    const QString toastName = QFileInfo(outPath).fileName();
    page->printToPdf([self, outPath, toastName](const QByteArray& data) {
        if (!self) return;
        if (data.isEmpty()) {
            self->showToast(I18n::t(QStringLiteral("Не удалось создать PDF")));
            return;
        }
        QSaveFile f(outPath);
        if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size() || !f.commit()) {
            self->showToast(I18n::t(QStringLiteral("Не удалось записать PDF")));
            return;
        }
        self->showToast(I18n::t(QStringLiteral("PDF сохранён: %1")).arg(toastName));
    }, QPageLayout(QPageSize(QPageSize::A4), QPageLayout::Portrait, QMarginsF(10, 10, 10, 10)));
}

void BrowserWindow::openDevTools()
{
    if (!m_current || !m_current->page()) return;
    BrowserTab* tab = m_current;
    if (QPointer<QWebEngineView> existing = m_devTools.value(tab)) {
        existing->showNormal();
        existing->raise();
        existing->activateWindow();
        return;
    }
    QWebEnginePage* inspected = tab->page();
    QWebEngineProfile* profile = inspected->profile();
    auto* devView = new QWebEngineView(static_cast<QWidget*>(nullptr));
    devView->setAttribute(Qt::WA_DeleteOnClose, true);
    devView->setWindowTitle(I18n::t(QStringLiteral("Инструменты разработчика — DeepTiz Browser")));
    devView->setWindowIcon(windowIcon());
    devView->resize(1180, 780);
    auto* devPage = new QWebEnginePage(profile, devView);
    devView->setPage(devPage);
    devPage->setBackgroundColor(m_core->theme()->colors().bgBase);
    devPage->setInspectedPage(inspected);
    m_devTools.insert(tab, devView);
    QPointer<BrowserTab> tabGuard(tab);
    connect(devView, &QObject::destroyed, this, [this, tab]() { m_devTools.remove(tab); });
    connect(tab, &QObject::destroyed, devView, [devView]() { devView->close(); });
    devView->show();
    devView->raise();
    devView->activateWindow();
}

void BrowserWindow::viewPageSource()
{
    if (!m_current) return;
    const QUrl u = m_current->url();
    const QString scheme = u.scheme().toLower();
    if (scheme != QLatin1String("http") && scheme != QLatin1String("https")) {
        showToast(I18n::t(QStringLiteral("Исходный код доступен только для веб-страниц")));
        return;
    }
    addTab(QUrl(QStringLiteral("view-source:") + u.toString()), true, false);
}

/* -------------------------------- navigation ------------------------------- */

void BrowserWindow::newTab()
{
    FolderItem* folder = m_current ? folderOfTab(m_current) : nullptr;
    BrowserTab* tab = addTab(QUrl(QStringLiteral("deeptiz://newtab")), true, false);
    if (folder && tab && m_tabStrip->folders().contains(folder) && m_tabToItem.contains(tab)) {
        m_tabStrip->setFolderCollapsed(folder, false);
        m_tabStrip->setItemFolder(m_tabToItem.value(tab), folder);
        updateTabItem(tab);
        updateWindowTitle();
    }
}

void BrowserWindow::newWindow()
{
    m_core->openWindow({}, false);
}

void BrowserWindow::newPrivateWindow()
{
    m_core->openWindow({}, true);
}

void BrowserWindow::openStartLinks(const QList<QUrl>& urls, BrowserTab* source)
{
    if (urls.isEmpty()) return;
    const QPointer<BrowserWindow> self(this);
    const QPointer<BrowserTab> tab(source?source:m_current);
    const auto eligible=[self,tab]() {
        return self && tab && self->m_current==tab && !self->m_private && !self->isSplitActive()
            && !self->isTabPinned(tab) && !self->folderOfTab(tab) && tab->canReuseStart()
            && (!self->m_embeddedPrompt || !self->m_embeddedPrompt->isVisible())
            && (!self->m_settingsPanel || !self->m_settingsPanel->isVisible())
            && (!self->m_toolbar || !self->m_toolbar->addressBar()->hasNavigationDraft());
    };
    if (m_startReusePending || !eligible()) {
        for (const auto& url:urls) addTab(url,true,false);
        return;
    }
    m_startReusePending=true;
    const auto serial=tab->startInteractionSerial();
    auto done=std::make_shared<bool>(false);
    auto finish=[self,tab,eligible,serial,urls,done](bool blank) {
        if (*done) return; *done=true;
        if (!self || !self->m_startReusePending) return;
        self->m_startReusePending=false;
        int first=0;
        if (blank && eligible() && tab->startInteractionSerial()==serial) {
            tab->loadUrl(urls.first());
            first=1;
        }
        // Open subsequent targets in separate tabs and never replace a loaded site.
        for (int i=first;i<urls.size();++i) self->addTab(urls.at(i),true,false);
    };
    // This constant script runs only in the trusted built-in start page.
    // Unknown or not-ready UI state means preserve the old page.
    tab->page()->runJavaScript(QStringLiteral(
        "(function(){var s=document.getElementById('searchInput');"
        "return !!(s && !s.value.trim() && window.DTWidgets && DTWidgets.canLeaveUnusedStart && DTWidgets.canLeaveUnusedStart());})()"),
        [self,finish](const QVariant& v) { if(self) QTimer::singleShot(0,self,[finish,blank=v.toBool()] { finish(blank); }); });
    QTimer::singleShot(800,this,[finish] { finish(false); });
}

void BrowserWindow::navigateCurrent(const QUrl& url)
{
    if (m_current) m_current->loadUrl(url);
    else addTab(url, true, false);
}

void BrowserWindow::openInternalPage(const QString& url, bool newTab)
{
    const QUrl u(url);
    if (newTab) addTab(u, true, false);
    else navigateCurrent(u);
}

void BrowserWindow::goBack()
{
    if (m_current) m_current->goBack();
}

void BrowserWindow::goForward()
{
    if (m_current) m_current->goForward();
}

void BrowserWindow::reloadCurrent()
{
    if (m_current) m_current->reload();
}

void BrowserWindow::reloadCurrentIgnoringCache()
{
    if (m_current) m_current->reloadIgnoringCache();
}

void BrowserWindow::stopCurrent()
{
    if (m_current) m_current->stop();
}

void BrowserWindow::goHome()
{
    const QString home = m_core->settings()->str(QStringLiteral("homepage")).trimmed();
    if (home.isEmpty()) navigateCurrent(QUrl(QStringLiteral("deeptiz://newtab")));
    else navigateCurrent(m_core->urlFromInput(home));
}

void BrowserWindow::focusAddress()
{
    if (m_toolbar) m_toolbar->focusAddress();
}

void BrowserWindow::zoomIn()
{
    applyZoomStep(m_current, 1);
}

void BrowserWindow::zoomOut()
{
    applyZoomStep(m_current, -1);
}

void BrowserWindow::zoomReset()
{
    if (!m_current) return;
    m_current->resetZoom();
    showZoomIndicator(m_current->zoomFactor());
}

void BrowserWindow::applyZoomStep(BrowserTab* tab, int steps)
{
    if (!tab || !m_tabs.contains(tab) || steps == 0) return;
    const qreal next = qBound(0.3, tab->zoomFactor() + steps * 0.1, 3.0);
    tab->setZoomFactor(next);
    showZoomIndicator(tab->zoomFactor());
}

void BrowserWindow::styleZoomIndicator()
{
    if (!m_zoomPill) return;
    const ThemeColors c = m_core->theme()->colors();
    m_zoomPill->setStyleSheet(QStringLiteral(
        "QLabel { background: rgba(%1,%2,%3,228); color: %4; border: 1px solid rgba(235,235,240,0.18);"
        " border-radius: 17px; padding: 7px 15px; font-size: 14px; font-weight: 600; }")
        .arg(c.surfaceAlt.red()).arg(c.surfaceAlt.green()).arg(c.surfaceAlt.blue()).arg(c.text.name()));
}

void BrowserWindow::showZoomIndicator(qreal zoom)
{
    if (!m_zoomPill) {
        m_zoomPill = new QLabel(this);
        m_zoomPill->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        m_zoomPill->setAlignment(Qt::AlignCenter);
        m_zoomFx = new QGraphicsOpacityEffect(m_zoomPill);
        m_zoomPill->setGraphicsEffect(m_zoomFx);
        m_zoomTimer = new QTimer(this);
        m_zoomTimer->setSingleShot(true);
        connect(m_zoomTimer, &QTimer::timeout, this, [this]() {
            if (!m_zoomPill || !m_zoomFx) return;
            auto* anim = new QPropertyAnimation(m_zoomFx, "opacity", this);
            anim->setDuration(260);
            anim->setStartValue(m_zoomFx->opacity());
            anim->setEndValue(0.0);
            anim->setEasingCurve(QEasingCurve::OutCubic);
            connect(anim, &QPropertyAnimation::finished, this, [this]() {
                if (m_zoomPill) m_zoomPill->hide();
            });
            anim->start(QAbstractAnimation::DeleteWhenStopped);
        });
        styleZoomIndicator();
    }
    const int pct = qRound(zoom * 100.0);
    m_zoomPill->setText(QStringLiteral("%1%").arg(pct));
    m_zoomPill->adjustSize();
    int cx = width() / 2;
    int top = 0;
    if (m_mainArea) {
        const QPoint origin = m_mainArea->mapTo(this, QPoint(0, 0));
        cx = origin.x() + m_mainArea->width() / 2;
        top = origin.y() + 74;
    }
    int x = qBound(10, cx - m_zoomPill->width() / 2, qMax(10, width() - m_zoomPill->width() - 10));
    int y = qBound(10, top, qMax(10, height() - m_zoomPill->height() - 10));
    m_zoomPill->move(x, y);
    m_zoomPill->show();
    m_zoomPill->raise();
    if (m_zoomFx) {
        const bool wasHidden = m_zoomFx->opacity() < 0.05;
        if (wasHidden) {
            m_zoomFx->setOpacity(0.0);
            auto* anim = new QPropertyAnimation(m_zoomFx, "opacity", this);
            anim->setDuration(140);
            anim->setStartValue(0.0);
            anim->setEndValue(1.0);
            anim->setEasingCurve(QEasingCurve::OutCubic);
            anim->start(QAbstractAnimation::DeleteWhenStopped);
        }
    }
    if (m_zoomTimer) m_zoomTimer->start(1100);
}

void BrowserWindow::toggleBookmarkForCurrent()
{
    if (!m_current) return;
    const QUrl u = m_current->url();
    if (!u.isValid() || u.isEmpty()) return;
    const QString s = u.toString();
    if (m_core->bookmarks()->contains(s)) {
        m_core->bookmarks()->remove(s);
    } else {
        QString title = m_current->title().trimmed();
        if (title.isEmpty()) title = dt::prettyUrl(u);
        m_core->bookmarks()->add(s, title);
    }
}

/* ---------------------------------- find ----------------------------------- */

void BrowserWindow::showFindBar()
{
    if (!m_current || m_mediaFullScreen || isFullScreen()) return;
    if(!m_findBar) {
        // The search bar is only visible after Ctrl+F. Instantiate it in
        // exactly the same layout position and theme when first requested.
        auto* mainLay=qobject_cast<QVBoxLayout*>(m_mainArea->layout());
        if(!mainLay)return;
        m_findBar=new FindBar(m_core->theme(),m_mainArea);
        m_findBar->hide();
        m_findBar->setCompact(m_core->theme()->compact());
        mainLay->insertWidget(mainLay->indexOf(m_viewSplit),m_findBar);
        connect(m_findBar,&FindBar::searchRequested,this,&BrowserWindow::onFindRequested);
        connect(m_findBar,&FindBar::closed,this,&BrowserWindow::hideFindBar);
    }
    m_findOpen = true;
    applyChromeVisibility();
    m_findBar->setResult(0, -1);
    m_findBar->focusEdit();
}

void BrowserWindow::hideFindBar()
{
    m_findOpen = false;
    if (m_findBar) {
        m_findBar->hide();
        m_findBar->setResult(0, -1);
    }
    if (m_current) {
        m_current->clearFind();
        if (m_current->view()) m_current->view()->setFocus();
    }
    applyChromeVisibility();
}

void BrowserWindow::onFindRequested(const QString& text, bool backward)
{
    if (m_current) m_current->findText(text, backward);
    if (text.isEmpty() && m_findBar) m_findBar->setResult(0, -1);
}

/* --------------------------------- escape ---------------------------------- */

void BrowserWindow::handleEscape()
{
    if (m_splash && m_splash->isActive()) {
        m_splash->skip();
        return;
    }
    if (m_embeddedPrompt && m_embeddedPrompt->isVisible()) { m_embeddedPrompt->dismiss(); return; }
    if (m_extensionPopup && m_extensionPopup->isVisible()) { m_extensionPopup->close(); return; }
    if (m_extensionsPanel && m_extensionsPanel->isVisible()) { m_extensionsPanel->hide(); return; }
    if (m_downloadsPanel && m_downloadsPanel->isVisible()) {
        m_downloadsPanel->closeAnimated();
        return;
    }
    if (m_settingsPanel && m_settingsPanel->isVisible()) {
        m_settingsPanel->closeAnimated();
        return;
    }
    if (m_findOpen) {
        hideFindBar();
        return;
    }
    if (m_mediaFullScreen) {
        exitMediaFullScreen(true);
        return;
    }
    if (isFullScreen()) {
        toggleFullScreen();
        return;
    }
    if (m_toolbar && m_toolbar->addressBar()->isEditing()) {
        m_toolbar->clearAddressFocus();
        return;
    }
    if (m_current && m_current->isLoading()) {
        m_current->stop();
        return;
    }
    // The global Qt shortcut otherwise consumes Escape before the internal
    // start page can dismiss its search history. Do not send keys to websites.
    if (m_current && m_current->page()) {
        const QUrl u = m_current->page()->url();
        if (u.scheme() == QLatin1String("deeptiz") && u.host() == QLatin1String("newtab")) {
            m_current->page()->runJavaScript(QStringLiteral(
                "if(location.protocol==='deeptiz:'&&location.hostname==='newtab')"
                "document.dispatchEvent(new KeyboardEvent('keydown',{key:'Escape',bubbles:true,cancelable:true}));"));
        }
    }
}

/* ------------------------------- fullscreen -------------------------------- */

void BrowserWindow::toggleFullScreen()
{
    if (m_mediaFullScreen) return;
    if (isFullScreen()) {
        if (m_wasMaximizedBeforeFullScreen) showMaximized();
        else showNormal();
    } else {
        m_wasMaximizedBeforeFullScreen = isMaximized();
        showFullScreen();
    }
    // WindowStateChange now owns chrome visibility for the state transition.
    // Avoid a second immediate relayout of the WebEngine viewport.
}

void BrowserWindow::handleFullScreenRequest(QWebEngineFullScreenRequest request)
{
    if (request.toggleOn()) {
        request.accept();
        if (!m_mediaFullScreen) {
            m_mediaFullScreen = true;
            m_wasMaximizedBeforeFullScreen = isMaximized();
        }
        if (isFullScreen()) applyChromeVisibility();
        else showFullScreen();
    } else {
        request.accept();
        exitMediaFullScreen(false);
    }
}

void BrowserWindow::enterMediaFullScreen()
{
    if (m_mediaFullScreen) return;
    m_mediaFullScreen = true;
    m_wasMaximizedBeforeFullScreen = isMaximized();
    if (isFullScreen()) applyChromeVisibility();
    else showFullScreen();
}

void BrowserWindow::exitMediaFullScreen(bool notifyPage)
{
    if (!m_mediaFullScreen) return;
    m_mediaFullScreen = false;
    if (notifyPage && m_current && m_current->page()) {
        m_current->page()->triggerAction(QWebEnginePage::ExitFullScreen);
    }
    const bool stateTransition = isFullScreen();
    if (m_wasMaximizedBeforeFullScreen) showMaximized();
    else showNormal();
    if (!stateTransition) applyChromeVisibility();
}

/* ------------------------------- new windows ------------------------------- */

void BrowserWindow::handleNewWindowRequest(BrowserTab* opener, QWebEngineNewWindowRequest& request)
{
    const auto destination = request.destination();
    const bool background = destination == QWebEngineNewWindowRequest::InNewBackgroundTab;
    const bool userInitiated = request.isUserInitiated();
    if (m_core->settings()->flag(QStringLiteral("blockPopups")) && !userInitiated) {
        return; // request is destroyed without openIn() -> popup blocked
    }
    BrowserTab* tab = addTab(QUrl(QStringLiteral("deeptiz://newtab")), false, true);
    tab->ensureView(false);
    const QUrl requested = request.requestedUrl();
    const bool popupFlow = !background && (destination == QWebEngineNewWindowRequest::InNewDialog
        || destination == QWebEngineNewWindowRequest::InNewWindow || requested.isEmpty()
        || requested == QUrl(QStringLiteral("about:blank"))
        || (requested.scheme() == QLatin1String("https")
            && requested.host().compare(QLatin1String("accounts.google.com"), Qt::CaseInsensitive) == 0));
    // A login popup needs its opener to keep processing postMessage and callbacks.
    // Keep only those linked pages alive; normal background tabs retain memory saving.
    if (popupFlow && opener && m_tabs.contains(opener)) {
        m_popupOpeners.insert(tab, QPointer<BrowserTab>(opener));
        opener->activate();
    }
    const QPointer<BrowserTab> guard(tab);
    connect(tab->page(), &QWebEnginePage::windowCloseRequested, this, [this, guard]() {
        // Qt emits this only for a page allowed to close itself. Do not connect
        // ordinary top-level tabs; avoid destroying the page in its callback.
        QTimer::singleShot(0, this, [this, guard]() {
            if (guard && m_tabs.contains(guard.data())) closeTab(guard.data());
        });
    });
    request.openIn(tab->page());
    if (!background) setCurrentTab(tab);
}

/* ------------------------------- context menu ------------------------------ */

void BrowserWindow::showPageContextMenu(BrowserTab* tab, const QPoint& globalPos, const ContextMenuData& d)
{
    if (!tab) return;
    const ThemeColors c = m_core->theme()->colors();
    QMenu menu(this);
    menu.setAttribute(Qt::WA_TranslucentBackground, true);

    auto add = [&](const QString& icon, const QString& text, auto&& fn, bool enabled = true) {
        QAction* a = menu.addAction(Icons::icon(icon, c.muted, c.text), text);
        a->setEnabled(enabled);
        connect(a, &QAction::triggered, this, fn);
        return a;
    };

    const bool hasLink = d.linkUrl.isValid() && !d.linkUrl.isEmpty();
    const bool isImage = d.mediaUrl.isValid() && !d.mediaUrl.isEmpty()
                         && d.mediaType == static_cast<int>(QWebEngineContextMenuRequest::MediaTypeImage);
    const bool hasSelection = !d.selectedText.isEmpty();

    if (hasLink) {
        add(QStringLiteral("plus"), I18n::t(QStringLiteral("Открыть в новой вкладке")), [this, tab, d]() {
            if (!m_tabs.contains(tab)) return;
            addTab(d.linkUrl, true, false);
        });
        add(QStringLiteral("copy"), I18n::t(QStringLiteral("Открыть в фоновой вкладке")), [this, d]() {
            addTab(d.linkUrl, false, true);
        });
        add(QStringLiteral("shield"), I18n::t(QStringLiteral("Открыть в приватном окне")), [this, d]() {
            m_core->openWindow({ d.linkUrl.toString() }, true);
        });
        add(QStringLiteral("copy"), I18n::t(QStringLiteral("Копировать ссылку")), [d]() {
            QApplication::clipboard()->setText(d.linkUrl.toString());
        });
        menu.addSeparator();
    }

    if (isImage) {
        add(QStringLiteral("external"), I18n::t(QStringLiteral("Открыть изображение в новой вкладке")), [this, d]() {
            addTab(d.mediaUrl, true, false);
        });
        add(QStringLiteral("download"), I18n::t(QStringLiteral("Сохранить изображение…")), [tab, d]() {
            if (tab && tab->page()) {
                QString name = QFileInfo(d.mediaUrl.path()).fileName();
                tab->page()->download(d.mediaUrl, name);
            }
        });
        add(QStringLiteral("copy"), I18n::t(QStringLiteral("Копировать адрес изображения")), [d]() {
            QApplication::clipboard()->setText(d.mediaUrl.toString());
        });
        menu.addSeparator();
    }

    if (d.editable) {
        add(QStringLiteral("code"), I18n::t(QStringLiteral("Вырезать")), [tab]() {
            if (tab && tab->page()) tab->page()->triggerAction(QWebEnginePage::Cut);
        }, hasSelection);
        add(QStringLiteral("copy"), I18n::t(QStringLiteral("Копировать")), [tab]() {
            if (tab && tab->page()) tab->page()->triggerAction(QWebEnginePage::Copy);
        }, hasSelection);
        add(QStringLiteral("plus"), I18n::t(QStringLiteral("Вставить")), [tab]() {
            if (tab && tab->page()) tab->page()->triggerAction(QWebEnginePage::Paste);
        });
        add(QStringLiteral("check"), I18n::t(QStringLiteral("Выделить всё")), [tab]() {
            if (tab && tab->page()) tab->page()->triggerAction(QWebEnginePage::SelectAll);
        });
        menu.addSeparator();
    } else if (hasSelection) {
        add(QStringLiteral("copy"), I18n::t(QStringLiteral("Копировать")), [d]() {
            QApplication::clipboard()->setText(d.selectedText);
        });
        menu.addSeparator();
    }

    add(QStringLiteral("arrow-left"), I18n::t(QStringLiteral("Назад")), [tab]() {
        if (tab) tab->goBack();
    }, tab->canGoBack());
    add(QStringLiteral("arrow-right"), I18n::t(QStringLiteral("Вперёд")), [tab]() {
        if (tab) tab->goForward();
    }, tab->canGoForward());
    add(QStringLiteral("rotate-cw"), I18n::t(QStringLiteral("Обновить")), [tab]() {
        if (tab) tab->reload();
    });
    menu.addSeparator();
    const QString pageUrl = (d.pageUrl.isValid() && !d.pageUrl.isEmpty()) ? d.pageUrl.toString() : tab->urlString();
    add(QStringLiteral("copy"), I18n::t(QStringLiteral("Копировать адрес страницы")), [pageUrl]() {
        QApplication::clipboard()->setText(pageUrl);
    });
    const QUrl cur = (d.pageUrl.isValid() && !d.pageUrl.isEmpty()) ? d.pageUrl : tab->url();
    const bool canPrivate = !m_private && (cur.scheme() == QLatin1String("http") || cur.scheme() == QLatin1String("https"));
    if (canPrivate) {
        add(QStringLiteral("shield"), I18n::t(QStringLiteral("Открыть страницу в приватном окне")), [this, cur]() {
            m_core->openWindow({ cur.toString() }, true);
        });
    }

    menu.exec(globalPos);
}

FolderItem* BrowserWindow::folderOfTab(BrowserTab* tab) const
{
    if (!tab || !m_tabStrip) return nullptr;
    TabItem* item = m_tabToItem.value(tab, nullptr);
    return item ? m_tabStrip->folderOf(item) : nullptr;
}

void BrowserWindow::promptText(const QString& title, const QString& initial, const QString& okLabel,
                               std::function<void(const QString&)> cb)
{
    const ThemeColors c = m_core->theme()->colors();
    QDialog dlg(this);
    dlg.setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
    dlg.setAttribute(Qt::WA_TranslucentBackground, true);
    dlg.setModal(true);
    auto* outer = new QVBoxLayout(&dlg);
    outer->setContentsMargins(18, 18, 18, 18);
    auto* panel = new QFrame(&dlg);
    panel->setObjectName(QStringLiteral("dtPromptPanel"));
    panel->setFixedWidth(420);
    panel->setStyleSheet(QStringLiteral(
        "QFrame#dtPromptPanel { background: %1; border: 1px solid rgba(235,235,240,0.18); border-radius: 14px; }"
        "QLabel#dtPromptTitle { color: %2; font-size: 14px; font-weight: 600; background: transparent; }"
        "QLineEdit#dtPromptEdit { background: rgba(0,0,0,0.30); color: %2; border: 1px solid rgba(235,235,240,0.18); border-radius: 9px; padding: 8px 10px; font-size: 13px; }"
        "QLineEdit#dtPromptEdit:focus { border-color: rgba(235,235,240,0.42); }")
        .arg(hexCss(c.surfaceAlt), hexCss(c.text)));
    auto* lay = new QVBoxLayout(panel);
    lay->setContentsMargins(18, 16, 18, 14);
    lay->setSpacing(10);
    auto* lbl = new QLabel(title, panel);
    lbl->setObjectName(QStringLiteral("dtPromptTitle"));
    auto* edit = new QLineEdit(panel);
    edit->setObjectName(QStringLiteral("dtPromptEdit"));
    edit->setText(initial);
    edit->selectAll();
    auto* row = new QHBoxLayout();
    row->setSpacing(8);
    row->addStretch(1);
    auto* cancel = new QPushButton(I18n::t(QStringLiteral("Отмена")), panel);
    auto* okBtn = new QPushButton(okLabel, panel);
    okBtn->setDefault(true);
    row->addWidget(cancel);
    row->addWidget(okBtn);
    lay->addWidget(lbl);
    lay->addWidget(edit);
    lay->addLayout(row);
    outer->addWidget(panel);
    connect(okBtn, &QPushButton::clicked, &dlg, &QDialog::accept);
    connect(cancel, &QPushButton::clicked, &dlg, &QDialog::reject);
    connect(edit, &QLineEdit::returnPressed, &dlg, &QDialog::accept);
    dlg.adjustSize();
    const QPoint center = mapToGlobal(rect().center());
    dlg.move(center.x() - dlg.width() / 2, center.y() - dlg.height() / 2);
    edit->setFocus(Qt::PopupFocusReason);
    edit->selectAll();
    if (dlg.exec() == QDialog::Accepted) {
        cb(edit->text().trimmed());
    }
}

void BrowserWindow::renameTab(BrowserTab* tab)
{
    if (!tab) return;
    QPointer<BrowserTab> tabPtr(tab);
    const QString initial = tab->displayTitle();
    promptText(I18n::t(QStringLiteral("Переименовать вкладку")), initial, I18n::t(QStringLiteral("Переименовать")),
               [this, tabPtr](const QString& title) {
        if (!tabPtr || !m_tabs.contains(tabPtr)) return;
        tabPtr->setCustomTitle(title);
        updateTabItem(tabPtr);
        if (tabPtr == m_current) updateWindowTitle();
    });
}

FolderItem* BrowserWindow::createFolderWithTab(BrowserTab* tab)
{
    if (!tab || !m_tabStrip) return nullptr;
    QPointer<BrowserTab> tabPtr(tab);
    promptText(I18n::t(QStringLiteral("Новая папка вкладок")), I18n::t(QStringLiteral("Папка")), I18n::t(QStringLiteral("Создать")),
               [this, tabPtr](const QString& name) {
        if (!m_tabStrip) return;
        const QString clean = name.trimmed().isEmpty() ? I18n::t(QStringLiteral("Папка")) : name.trimmed();
        FolderItem* folder = m_tabStrip->addFolder(clean);
        if (tabPtr && m_tabToItem.contains(tabPtr)) {
            m_tabStrip->setItemFolder(m_tabToItem.value(tabPtr), folder);
            updateTabItem(tabPtr);
            updateWindowTitle();
        }
    });
    return nullptr;
}

void BrowserWindow::renameFolder(FolderItem* folder)
{
    if (!folder || !m_tabStrip) return;
    QPointer<FolderItem> folderPtr(folder);
    promptText(I18n::t(QStringLiteral("Переименовать папку")), folder->title(), I18n::t(QStringLiteral("Переименовать")),
               [this, folderPtr](const QString& name) {
        if (!folderPtr || !m_tabStrip || name.trimmed().isEmpty()) return;
        if (!m_tabStrip->folders().contains(folderPtr)) return;
        m_tabStrip->setFolderTitle(folderPtr, name.trimmed());
    });
}

void BrowserWindow::moveTabToFolder(BrowserTab* tab, FolderItem* folder)
{
    if (!tab || !m_tabStrip) return;
    TabItem* item = m_tabToItem.value(tab, nullptr);
    if (!item) return;
    if (folder && !m_tabStrip->folders().contains(folder)) return;
    if (folder) {
        m_tabStrip->setFolderCollapsed(folder, false);
    }
    m_tabStrip->setItemFolder(item, folder);
    m_tabStrip->setCurrentIndex(m_tabs.indexOf(m_current));
}

void BrowserWindow::newTabInFolder(FolderItem* folder)
{
    if (!folder || !m_tabStrip || !m_tabStrip->folders().contains(folder)) return;
    m_tabStrip->setFolderCollapsed(folder, false);
    BrowserTab* tab = addTab(QUrl(QStringLiteral("deeptiz://newtab")), true, false);
    if (tab && m_tabToItem.contains(tab)) {
        m_tabStrip->setItemFolder(m_tabToItem.value(tab), folder);
        updateTabItem(tab);
        updateWindowTitle();
    }
}

void BrowserWindow::closeFolderTabs(FolderItem* folder)
{
    if (!folder || !m_tabStrip) return;
    const QList<TabItem*> items = [&]() {
        QList<TabItem*> out;
        for (BrowserTab* t : std::as_const(m_tabs)) {
            TabItem* it = m_tabToItem.value(t, nullptr);
            if (it && m_tabStrip->folderOf(it) == folder) out << it;
        }
        return out;
    }();
    for (TabItem* it : items) {
        BrowserTab* t = m_itemToTab.value(it, nullptr);
        if (t && m_tabs.contains(t)) closeTab(t);
    }
}

void BrowserWindow::onFolderToggled(FolderItem* folder)
{
    if (!folder || !folder->isCollapsed() || !m_current) return;
    if (folderOfTab(m_current) != folder) return;
    for (BrowserTab* t : std::as_const(m_tabs)) {
        if (t && folderOfTab(t) != folder) {
            setCurrentTab(t);
            return;
        }
    }
}

void BrowserWindow::showTabStripContextMenu(const QPoint& globalPos)
{
    const ThemeColors c = m_core->theme()->colors();
    QMenu menu(this);
    menu.setAttribute(Qt::WA_TranslucentBackground, true);
    auto add = [&](const QString& icon, const QString& text, auto&& fn, bool enabled = true) {
        QAction* a = menu.addAction(Icons::icon(icon, c.muted, c.text), text);
        a->setEnabled(enabled);
        connect(a, &QAction::triggered, this, fn);
        return a;
    };
    add(QStringLiteral("plus"), I18n::t(QStringLiteral("Новая вкладка")), [this]() { newTab(); });
    add(QStringLiteral("folder"), I18n::t(QStringLiteral("Новая папка вкладок…")), [this]() {
        if (m_current) createFolderWithTab(m_current);
    }, m_current != nullptr);
    if (m_current) {
        add(QStringLiteral("folder"), I18n::t(QStringLiteral("Переименовать текущую вкладку…")), [this]() { renameTab(m_current); });
    }
    QList<FolderItem*> folders = m_tabStrip ? m_tabStrip->folders() : QList<FolderItem*>();
    if (!folders.isEmpty()) {
        menu.addSeparator();
        add(QStringLiteral("folder"), I18n::t(QStringLiteral("Свернуть все папки")), [this]() {
            if (!m_tabStrip) return;
            for (FolderItem* f : m_tabStrip->folders()) m_tabStrip->setFolderCollapsed(f, true);
            onFolderToggled(nullptr);
            if (m_current) {
                for (BrowserTab* t : std::as_const(m_tabs)) {
                    if (t && !folderOfTab(t)) { setCurrentTab(t); break; }
                }
            }
            if (m_tabStrip) m_tabStrip->setCurrentIndex(m_tabs.indexOf(m_current));
        });
        add(QStringLiteral("folder"), I18n::t(QStringLiteral("Развернуть все папки")), [this]() {
            if (!m_tabStrip) return;
            for (FolderItem* f : m_tabStrip->folders()) m_tabStrip->setFolderCollapsed(f, false);
        });
    }
    menu.exec(globalPos);
}

void BrowserWindow::showFolderContextMenu(FolderItem* folder, const QPoint& globalPos)
{
    if (!folder || !m_tabStrip) return;
    const ThemeColors c = m_core->theme()->colors();
    QMenu menu(this);
    menu.setAttribute(Qt::WA_TranslucentBackground, true);
    auto add = [&](const QString& icon, const QString& text, auto&& fn, bool enabled = true) {
        QAction* a = menu.addAction(Icons::icon(icon, c.muted, c.text), text);
        a->setEnabled(enabled);
        connect(a, &QAction::triggered, this, fn);
        return a;
    };
    const int count = m_tabStrip->itemsInFolder(folder).size();
    QAction* head = menu.addAction(Icons::icon(QStringLiteral("folder"), c.muted, c.text),
                                   I18n::t(QStringLiteral("%1 · вкладок: %2")).arg(folder->title()).arg(count));
    head->setEnabled(false);
    menu.addSeparator();
    add(QStringLiteral("folder"), I18n::t(QStringLiteral("Переименовать папку…")), [this, folder]() { renameFolder(folder); });
    add(QStringLiteral("copy"), folder->isCollapsed() ? I18n::t(QStringLiteral("Развернуть папку")) : I18n::t(QStringLiteral("Свернуть папку")),
        [this, folder]() {
            if (!m_tabStrip || !m_tabStrip->folders().contains(folder)) return;
            m_tabStrip->setFolderCollapsed(folder, !folder->isCollapsed());
            onFolderToggled(folder);
        });
    add(QStringLiteral("plus"), I18n::t(QStringLiteral("Новая вкладка в папке")), [this, folder]() { newTabInFolder(folder); });
    menu.addSeparator();
    add(QStringLiteral("x-circle"), I18n::t(QStringLiteral("Закрыть все вкладки папки")), [this, folder]() { closeFolderTabs(folder); },
        count > 0);
    add(QStringLiteral("trash"), I18n::t(QStringLiteral("Удалить папку (вкладки останутся)")), [this, folder]() {
        if (m_tabStrip) m_tabStrip->removeFolder(folder);
    });
    menu.exec(globalPos);
}

void BrowserWindow::showTabContextMenu(BrowserTab* tab, const QPoint& globalPos)
{
    if (!tab) return;
    const ThemeColors c = m_core->theme()->colors();
    QMenu menu(this);
    menu.setAttribute(Qt::WA_TranslucentBackground, true);
    auto add = [&](const QString& icon, const QString& text, auto&& fn, bool enabled = true) {
        QAction* a = menu.addAction(Icons::icon(icon, c.muted, c.text), text);
        a->setEnabled(enabled);
        connect(a, &QAction::triggered, this, fn);
        return a;
    };
    add(QStringLiteral("plus"), I18n::t(QStringLiteral("Новая вкладка")), [this]() { newTab(); });
    add(QStringLiteral("rotate-cw"), I18n::t(QStringLiteral("Перезагрузить")), [tab]() { tab->reload(); });
    add(QStringLiteral("copy"), I18n::t(QStringLiteral("Дублировать")), [this, tab]() { duplicateTab(tab); });
    add(QStringLiteral("folder"), I18n::t(QStringLiteral("Переименовать вкладку…")), [this, tab]() { renameTab(tab); });
    if (tab->hasCustomTitle()) {
        add(QStringLiteral("x-circle"), I18n::t(QStringLiteral("Сбросить своё название")), [this, tab]() { tab->setCustomTitle(QString()); });
    }
    const bool pinned = isTabPinned(tab);
    add(QStringLiteral("pin"), pinned ? I18n::t(QStringLiteral("Открепить вкладку")) : I18n::t(QStringLiteral("Закрепить вкладку")),
        [this, tab]() { setTabPinned(tab, !isTabPinned(tab)); });
    const bool inSplit = isSplitActive() && (tab == m_splitLeft || tab == m_splitRight);
    if (inSplit) {
        add(QStringLiteral("x-circle"), I18n::t(QStringLiteral("Закрыть разделённый режим")), [this, tab]() { unsplitView(tab); });
    } else if (tab != m_current && m_current) {
        add(QStringLiteral("external"), I18n::t(QStringLiteral("Открыть рядом с текущей (разделить экран)")),
            [this, tab]() { splitWithTab(m_current, tab); });
    }
    if (m_tabs.size() > 1) {
        QMenu* splitMenu = menu.addMenu(Icons::icon(QStringLiteral("external"), c.muted, c.text),
                                        I18n::t(QStringLiteral("Разделить экран с…")));
        splitMenu->setAttribute(Qt::WA_TranslucentBackground, true);
        for (BrowserTab* other : std::as_const(m_tabs)) {
            if (other == tab) continue;
            const QString label = other->displayTitle().trimmed().isEmpty()
                                  ? dt::prettyUrl(other->url()) : other->displayTitle().trimmed();
            QAction* sa = splitMenu->addAction(Icons::icon(QStringLiteral("globe"), c.muted, c.text), label);
            connect(sa, &QAction::triggered, this, [this, tab, other]() {
                if (m_tabs.contains(tab) && m_tabs.contains(other)) splitWithTab(tab, other);
            });
        }
    }
    menu.addSeparator();
    QMenu* folderMenu = menu.addMenu(Icons::icon(QStringLiteral("folder"), c.muted, c.text), I18n::t(QStringLiteral("Переместить в папку")));
    folderMenu->setAttribute(Qt::WA_TranslucentBackground, true);
    FolderItem* currentFolder = folderOfTab(tab);
    if (currentFolder) {
        QAction* un = folderMenu->addAction(I18n::t(QStringLiteral("Без папки")));
        connect(un, &QAction::triggered, this, [this, tab]() { moveTabToFolder(tab, nullptr); });
    }
    const QList<FolderItem*> folders = m_tabStrip ? m_tabStrip->folders() : QList<FolderItem*>();
    for (FolderItem* f : folders) {
        QAction* a = folderMenu->addAction(Icons::icon(QStringLiteral("folder"), c.muted, c.text), f->title());
        a->setCheckable(true);
        a->setChecked(f == currentFolder);
        connect(a, &QAction::triggered, this, [this, tab, f]() { moveTabToFolder(tab, f); });
    }
    if (!folders.isEmpty()) folderMenu->addSeparator();
    QAction* newFolderAct = folderMenu->addAction(Icons::icon(QStringLiteral("folder"), c.muted, c.text), I18n::t(QStringLiteral("＋ Новая папка…")));
    connect(newFolderAct, &QAction::triggered, this, [this, tab]() { createFolderWithTab(tab); });
    if (m_tabStrip && m_tabToItem.contains(tab)) {
        TabItem* item = m_tabToItem.value(tab);
        const bool canLeft = m_tabStrip->canMoveItem(item, -1);
        const bool canRight = m_tabStrip->canMoveItem(item, 1);
        if (canLeft || canRight) {
            menu.addSeparator();
            add(QStringLiteral("arrow-left"), I18n::t(QStringLiteral("Сдвинуть вкладку влево")),
                [this, item]() { if (m_tabStrip) m_tabStrip->moveItemStep(item, -1); }, canLeft);
            add(QStringLiteral("arrow-right"), I18n::t(QStringLiteral("Сдвинуть вкладку вправо")),
                [this, item]() { if (m_tabStrip) m_tabStrip->moveItemStep(item, 1); }, canRight);
        }
    }
    menu.addSeparator();
    add(QStringLiteral("x"), I18n::t(QStringLiteral("Закрыть вкладку")), [this, tab]() { closeTab(tab); });
    add(QStringLiteral("x-circle"), I18n::t(QStringLiteral("Закрыть другие вкладки")), [this, tab]() { closeOtherTabs(tab); },
        m_tabs.size() > 1);
    const int idx = m_tabs.indexOf(tab);
    add(QStringLiteral("x-circle"), I18n::t(QStringLiteral("Закрыть вкладки справа")), [this, tab]() { closeTabsToRight(tab); },
        idx >= 0 && idx < m_tabs.size() - 1);
    menu.addSeparator();
    add(QStringLiteral("history"), I18n::t(QStringLiteral("Открыть закрытую вкладку")), [this]() { reopenClosedTab(); },
        !m_closedUrls.isEmpty());
    menu.exec(globalPos);
}

/* -------------------------------- main menu -------------------------------- */

void BrowserWindow::showMenu()
{
    const ThemeColors c = m_core->theme()->colors();
    QMenu menu(this);
    menu.setAttribute(Qt::WA_TranslucentBackground, true);
    auto add = [&](const QString& icon, const QString& text, const QString& shortcut, auto&& fn) {
        QAction* a = menu.addAction(Icons::icon(icon, c.muted, c.text), text);
        if (!shortcut.isEmpty()) a->setShortcut(QKeySequence(shortcut));
        connect(a, &QAction::triggered, this, fn);
        return a;
    };

    add(QStringLiteral("plus"), I18n::t(QStringLiteral("Новая вкладка")), QStringLiteral("Ctrl+T"), [this]() { newTab(); });
    add(QStringLiteral("search"), I18n::t(QStringLiteral("Командная палитра")), QStringLiteral("Ctrl+K"), [this]() { runCommandPalette(); });
    if (isSplitActive()) {
        add(QStringLiteral("x-circle"), I18n::t(QStringLiteral("Закрыть разделённый режим")), QStringLiteral("Alt+Ctrl+U"),
            [this]() { unsplitView(m_current); });
    }
    add(QStringLiteral("folder"), I18n::t(QStringLiteral("Папка для вкладок…")), QString(), [this]() {
        if (m_current) createFolderWithTab(m_current);
    });
    add(QStringLiteral("web"), I18n::t(QStringLiteral("Новое окно")), QStringLiteral("Ctrl+N"), [this]() { newWindow(); });
    add(QStringLiteral("shield"), I18n::t(QStringLiteral("Новое приватное окно")), QStringLiteral("Ctrl+Shift+N"), [this]() { newPrivateWindow(); });
    menu.addSeparator();
    add(QStringLiteral("search"), I18n::t(QStringLiteral("Найти на странице")), QStringLiteral("Ctrl+F"), [this]() { showFindBar(); });
    QMenu* toolsMenu = menu.addMenu(Icons::icon(QStringLiteral("code"), c.muted, c.text), I18n::t(QStringLiteral("Инструменты")));
    toolsMenu->setAttribute(Qt::WA_TranslucentBackground, true);
    auto addTool = [&](const QString& icon, const QString& text, const QString& shortcut, auto&& fn) {
        QAction* a = toolsMenu->addAction(Icons::icon(icon, c.muted, c.text), text);
        if (!shortcut.isEmpty()) a->setShortcut(QKeySequence(shortcut));
        connect(a, &QAction::triggered, this, fn);
    };
    addTool(QStringLiteral("download"), I18n::t(QStringLiteral("Скриншот страницы")), QStringLiteral("Ctrl+Shift+S"), [this]() { captureScreenshot(); });
    addTool(QStringLiteral("download"), I18n::t(QStringLiteral("Сохранить страницу в PDF…")), QString(), [this]() { savePageAsPdf(); });
    addTool(QStringLiteral("code"), I18n::t(QStringLiteral("Исходный код страницы")), QStringLiteral("Ctrl+U"), [this]() { viewPageSource(); });
    addTool(QStringLiteral("code"), I18n::t(QStringLiteral("Инструменты разработчика")), QStringLiteral("F12"), [this]() { openDevTools(); });
    add(QStringLiteral("history"), I18n::t(QStringLiteral("История")), QStringLiteral("Ctrl+H"), [this]() {
        openInternalPage(QStringLiteral("deeptiz://history"));
    });
    add(QStringLiteral("bookmark"), I18n::t(QStringLiteral("Закладки")), QStringLiteral("Ctrl+Shift+O"), [this]() {
        openInternalPage(QStringLiteral("deeptiz://bookmarks"));
    });
    add(QStringLiteral("download"), I18n::t(QStringLiteral("Загрузки")), QStringLiteral("Ctrl+J"), [this]() {
        openInternalPage(QStringLiteral("deeptiz://downloads"));
    });
    menu.addSeparator();
    if (!m_private) add(QStringLiteral("lock"), I18n::t(QStringLiteral("Пароли и логины")), QStringLiteral("Ctrl+Shift+L"), [this]() {
        if (!m_private) showPasswordSettings();
    });
    add(QStringLiteral("settings"), I18n::t(QStringLiteral("Настройки")), QStringLiteral("Ctrl+,"), [this]() {
        showSettingsPanel();
    });
    add(QStringLiteral("trash"), I18n::t(QStringLiteral("Очистить данные…")), QString(), [this]() { clearAllDataWithConfirm(); });
    menu.addSeparator();
    add(QStringLiteral("info"), I18n::t(QStringLiteral("О браузере")), QString(), [this]() {
        showSettingsPanel(QStringLiteral("about"));
    });
    add(QStringLiteral("exit"), I18n::t(QStringLiteral("Выход")), QStringLiteral("Ctrl+Q"), [this]() {
        const QList<BrowserWindow*> windows = m_core->windows();
        for (BrowserWindow* w : windows) m_core->captureSession(w);
        m_core->settings()->saveNow();
        qApp->quit();
    });

    const QPoint pos = m_menuButton->mapToGlobal(QPoint(0, m_menuButton->height() + 2));
    menu.exec(pos);
}

void BrowserWindow::showSiteMenu()
{
    BrowserTab* tab = m_current;
    if (!tab) return;
    const QUrl u = tab->url();
    const QString host = u.host().toLower();
    const ThemeColors c = m_core->theme()->colors();
    QMenu menu(this);
    menu.setAttribute(Qt::WA_TranslucentBackground, true);

    QString title;
    if (u.scheme() == QLatin1String("deeptiz")) title = dt::prettyUrl(u) + I18n::t(QStringLiteral(" · внутренняя страница"));
    else if (host.isEmpty()) title = u.toString();
    else title = host + QStringLiteral(" · ") + (u.scheme() == QLatin1String("https") ? QStringLiteral("HTTPS") : u.scheme().toUpper());
    QAction* header = menu.addAction(Icons::icon(QStringLiteral("shield-check"), c.accent, c.accent), title);
    header->setEnabled(false);
    menu.addSeparator();

    const bool web = (u.scheme() == QLatin1String("http") || u.scheme() == QLatin1String("https")) && !host.isEmpty();
    if (web) {
        QAction* adAct = menu.addAction(I18n::t(QStringLiteral("Блокировка рекламы и трекеров на сайте")));
        adAct->setCheckable(true);
        adAct->setChecked(!m_core->isAdblockException(host));
        connect(adAct, &QAction::toggled, this, [this, host, tab](bool enabled) {
            m_core->setAdblockException(host, !enabled);
            QTimer::singleShot(0, this, [this, tab]() {
                if (m_tabs.contains(tab)) tab->reload();
            });
        });

        QAction* jsAct = menu.addAction(I18n::t(QStringLiteral("JavaScript на сайте")));
        jsAct->setCheckable(true);
        jsAct->setChecked(!m_core->isJsDisabled(host));
        connect(jsAct, &QAction::toggled, this, [this, host, tab](bool enabled) {
            m_core->setJsDisabled(host, !enabled);
            if (!m_tabs.contains(tab)) return;
            tab->applySiteOverrides();
            QTimer::singleShot(0, this, [this, tab]() {
                if (m_tabs.contains(tab)) tab->reload();
            });
        });
        menu.addSeparator();
        QAction* stats = menu.addAction(I18n::t(QStringLiteral("Заблокировано на этом сайте: %1"))
                                            .arg(m_core->adBlocker()->hostBlocked(host)));
        stats->setEnabled(false);
    } else {
        QAction* internalAct = menu.addAction(I18n::t(QStringLiteral("Внутренние страницы защищены от внешних сайтов")));
        internalAct->setEnabled(false);
    }
    QAction* rules = menu.addAction(I18n::t(QStringLiteral("Правил в фильтрах: %1")).arg(m_core->adBlocker()->ruleCount()));
    rules->setEnabled(false);
    QAction* session = menu.addAction(I18n::t(QStringLiteral("Заблокировано за сеанс: %1"))
                                          .arg(m_core->adBlocker()->sessionBlocked()));
    session->setEnabled(false);
    menu.exec(QCursor::pos());
}

void BrowserWindow::clearAllDataWithConfirm()
{
    const auto answer = QMessageBox::question(
        this, I18n::t(QStringLiteral("Очистить данные")),
        I18n::t(QStringLiteral("Очистить кэш, файлы cookie, историю и данные сайтов?\n"
                       "Закладки и настройки останутся на месте.")),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes) return;
    m_core->clearBrowsingData(QStringLiteral("all"));
    QMessageBox::information(this, QStringLiteral("DeepTiz Browser"),
                             I18n::t(QStringLiteral("Кэш, cookie и история очищены.\n"
                                            "Данные сайтов будут полностью удалены при следующем запуске.")));
}

/* --------------------------------- session --------------------------------- */

void BrowserWindow::showSplash()
{
    if (qEnvironmentVariableIsSet("DEEPTIZ_SKIP_SPLASH")) return;
    if (m_splash) {
        m_splash->raise();
        return;
    }
    m_splash = new SplashOverlay(m_core->theme(), QStringLiteral(":/images/logo-64.png"), this);
    m_splash->setGeometry(rect());
    connect(m_splash, &SplashOverlay::finished, this, [this]() {
        if (m_splash) {
            m_splash->deleteLater();
            m_splash = nullptr;
        }
        if (m_current && m_current->view()) m_current->view()->setFocus(Qt::OtherFocusReason);
        emit splashFinished();
    });
    m_splash->start();
}

void BrowserWindow::openInitial(const QStringList& urls)
{
    const QStringList pinnedUrls = m_private ? QStringList() : m_core->settings()->list(QStringLiteral("pinnedUrls"));
    int opened = 0;
    if (urls.isEmpty()) {
        addTab(QUrl(QStringLiteral("deeptiz://newtab")), true, false);
        ++opened;
    } else {
        for (const QString& raw : urls) {
            const QString s = raw.trimmed();
            if (s.isEmpty()) continue;
            QUrl u = m_core->urlFromInput(s);
            if (!u.isValid() || u.isEmpty()) continue;
            const bool first = (opened == 0);
            BrowserTab* tab = addTab(u, first, !first);
            if (tab && pinnedUrls.contains(u.toString())) setTabPinned(tab, true);
            ++opened;
        }
        if (opened == 0) {
            addTab(QUrl(QStringLiteral("deeptiz://newtab")), true, false);
            ++opened;
        }
    }
    if (m_private || pinnedUrls.isEmpty()) return;
    QStringList openUrls;
    for (BrowserTab* t : std::as_const(m_tabs)) openUrls << t->url().toString();
    for (const QString& raw : pinnedUrls) {
        const QString s = raw.trimmed();
        if (s.isEmpty() || openUrls.contains(s)) continue;
        const QUrl u(s);
        if (u.scheme() != QLatin1String("http") && u.scheme() != QLatin1String("https")) continue;
        BrowserTab* tab = addTab(u, false, true);
        if (tab) setTabPinned(tab, true);
    }
    if (m_current) {
        m_tabStrip->setCurrentIndex(m_tabs.indexOf(m_current));
        updateChromeForCurrentTab();
    }
}

QStringList BrowserWindow::sessionUrls() const
{
    if (m_private) return {};
    QStringList out;
    for (BrowserTab* tab : m_tabs) {
        const QUrl u = tab->url();
        if (!u.isValid()) continue;
        if (u.scheme() == QLatin1String("http") || u.scheme() == QLatin1String("https")) {
            out << u.toString();
        }
    }
    return out;
}
