#pragma once

#include <QHash>
#include <QList>
#include <QPoint>
#include <QPointer>
#include <QStringList>
#include <QUrl>
#include <QWidget>
#include <functional>

class AppCore;
class BrowserContext;
class BrowserTab;
class BrowserPromptPanel;
struct EmbeddedPrompt;
namespace dt { struct SavedLogin; }
class DownloadBar;
class DownloadsPanel;
class ExtensionsPanel;
class ExtensionPopup;
class DragPanel;
class FindBar;
class FolderItem;
class BookmarksBar;
class IconButton;
class PanelWidget;
class QHBoxLayout;
class QLabel;
class QScrollArea;
class QShortcut;
class QPropertyAnimation;
class QStackedWidget;
class QSplitter;
class SettingsPanel;
class SplashOverlay;
class QTimer;
class TabItem;
class TabStrip;
class Toolbar;
class Theme;
class QWebEngineView;
class QGraphicsOpacityEffect;
class QWebEngineFullScreenRequest;
class QWebEngineNewWindowRequest;
struct ContextMenuData;

class BrowserWindow : public QWidget
{
    Q_OBJECT
public:
    explicit BrowserWindow(AppCore* core, bool privateMode, QWidget* parent = nullptr, bool deferContext = false);
    void createContextIfNeeded();
    ~BrowserWindow() override;

    void openInitial(const QStringList& urls);
    void showSplash();
    bool isSplashActive() const { return m_splash != nullptr; }
    QStringList sessionUrls() const;
    bool isPrivate() const { return m_private; }
    void showPasswordSettings();
    void showEmbeddedPrompt(const EmbeddedPrompt& request, QObject* scope,
                            std::function<void(bool,const QString&)> callback);
    void offerPasswordSave(const dt::SavedLogin& login,BrowserTab* source);
    BrowserContext* context() const { return m_context; }
    void setTabPinned(BrowserTab* tab, bool pinned);
    bool isTabPinned(BrowserTab* tab) const;

    BrowserTab* addTab(const QUrl& url = QUrl(QStringLiteral("deeptiz://newtab")),
                       bool activate = true, bool lazy = false);
    void openStartLinks(const QList<QUrl>& urls, BrowserTab* source = nullptr);
    BrowserTab* currentTab() const { return m_current; }
    const QList<BrowserTab*>& tabs() const { return m_tabs; }
    void setCurrentTab(BrowserTab* tab);
    void onLanguageChanged();
    void closeTab(BrowserTab* tab);

    // Called by BrowserTab (page signals)
    void handleNewWindowRequest(BrowserTab* opener, QWebEngineNewWindowRequest& request);
    void handleFullScreenRequest(QWebEngineFullScreenRequest request);
    bool isTabVisibleInSplit(const BrowserTab* tab) const;
    bool isPopupFlowTab(const BrowserTab* tab) const;
    bool isSplitActive() const { return m_splitRight != nullptr; }
    void activatePaneForTab(BrowserTab* tab);
    void updateFontPanel(const QString& js);
    void updateTypingPanel(const QString& js);
    void showPageContextMenu(BrowserTab* tab, const QPoint& globalPos, const ContextMenuData& data);

signals:
    void firstPageLoaded();
    void splashFinished();

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void closeEvent(QCloseEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    void buildUi();
    void buildTitleBar();
    void buildBody();
    void setupShortcuts();
    void applyAppearanceSettings();
    void applyChromeVisibility();
    void updateSidebarGeometry();
    void showSidebarAnimated();
    void hideSidebarAnimated();
    void updateSidebarAutoHide();
    void applyBlur();
    void syncNativeWindowCorners();
    void applyThemeEverywhere();
    void updateMaximizeIcon();
    void repositionResizeHandles();

    void newTab();
    void newWindow();
    void newPrivateWindow();
    void closeCurrentTab();
    void reopenClosedTab();
    void duplicateTab(BrowserTab* tab);
    void closeOtherTabs(BrowserTab* tab);
    void closeTabsToRight(BrowserTab* tab);

    void navigateCurrent(const QUrl& url);
    void runCommandPalette();
    void splitWithTab(BrowserTab* a, BrowserTab* b);
    void unsplitView(BrowserTab* keepCurrent = nullptr);
    void updateSplitIndicators();
    void openInternalPage(const QString& url, bool newTab = false);
    void goBack();
    void goForward();
    void reloadCurrent();
    void reloadCurrentIgnoringCache();
    void stopCurrent();
    void goHome();
    void focusAddress();
    void zoomIn();
    void zoomOut();
    void zoomReset();
    void applyZoomStep(BrowserTab* tab, int steps);
    void showZoomIndicator(qreal zoom);
    void styleZoomIndicator();
    void toggleBookmarkForCurrent();
    void refreshBookmarkUi();
    void syncPinnedUrls();

    void showFindBar();
    void hideFindBar();
    void onFindRequested(const QString& text, bool backward);

    void showMenu();
    void showSiteMenu();
    void showTabContextMenu(BrowserTab* tab, const QPoint& globalPos);
    void showTabStripContextMenu(const QPoint& globalPos);
    void showFolderContextMenu(FolderItem* folder, const QPoint& globalPos);
    void onFolderToggled(FolderItem* folder);
    FolderItem* folderOfTab(BrowserTab* tab) const;
    void promptText(const QString& title, const QString& initial, const QString& okLabel, std::function<void(const QString&)> cb);
    void renameTab(BrowserTab* tab);
    void renameFolder(FolderItem* folder);
    FolderItem* createFolderWithTab(BrowserTab* tab);
    void moveTabToFolder(BrowserTab* tab, FolderItem* folder);
    void newTabInFolder(FolderItem* folder);
    void closeFolderTabs(FolderItem* folder);
    void toggleFullScreen();
    void enterMediaFullScreen();
    void exitMediaFullScreen(bool notifyPage = true);
    void handleEscape();

    void onTabTitleChanged(BrowserTab* tab);
    void onTabUrlChanged(BrowserTab* tab);
    void onTabIconChanged(BrowserTab* tab);
    void onTabLoadingChanged(BrowserTab* tab);
    void onTabProgressChanged(BrowserTab* tab);
    void onTabFindResult(BrowserTab* tab, int total, int active);
    void updateTabItem(BrowserTab* tab);
    void updateChromeForCurrentTab();
    void updateWindowTitle();
    void updateNavigationButtons();
    void onSettingsChanged(const QString& key, const QVariant& value);
    void onThemeChanged();
    void discardIdleTabs();
    void refreshDownloadBarVisibility();
    void showDownloadsPanel();
    void updateDownloadsButton();
    void showSettingsPanel(const QString& section = QString());
    void showExtensionsPanel();
    void openExtensionPage(const QString& id, const QString& page, const QString& title, bool options = false, QWidget* anchor = nullptr);
    void updatePinnedExtensions();
    void runExtensionAction(const QString& id);
    void installExtensionFromFileDialog();
    void updateAddressSuggestions();
    void closeSettingsPanel();
    bool isSettingsPanelOpen() const;
    void captureScreenshot();
    void savePageAsPdf();
    void openDevTools();
    void viewPageSource();
    void showToast(const QString& text);
    void positionEmbeddedPrompt();
    void clearAllDataWithConfirm();

    BrowserContext* m_context = nullptr;
    AppCore* m_core = nullptr;
    bool m_private = false;
    bool m_ownsContext = false;
    bool m_firstPageLoaded = false;

    QList<BrowserTab*> m_tabs;
    BrowserTab* m_current = nullptr;
    bool m_startReusePending = false;
    QHash<TabItem*, BrowserTab*> m_itemToTab;
    QHash<BrowserTab*, TabItem*> m_tabToItem;
    QHash<BrowserTab*, QPointer<BrowserTab>> m_popupOpeners;
    QList<QUrl> m_closedUrls;

    PanelWidget* m_titleBar = nullptr;
    QHBoxLayout* m_titleLayout = nullptr;
    QLabel* m_logo = nullptr;
    IconButton* m_menuButton = nullptr;
    IconButton* m_folderButton = nullptr;
    QWidget* m_brandBox = nullptr;
    QLabel* m_brandLabel = nullptr;
    QLabel* m_privateBadge = nullptr;
    TabStrip* m_tabStrip = nullptr;
    DragPanel* m_titleDrag = nullptr;
    IconButton* m_minButton = nullptr;
    IconButton* m_maxButton = nullptr;
    IconButton* m_closeButton = nullptr;

    QWidget* m_body = nullptr;
    QHBoxLayout* m_bodyLayout = nullptr;
    PanelWidget* m_sidebar = nullptr;
    QScrollArea* m_sidebarScroll = nullptr;
    QPropertyAnimation* m_sidebarAnim = nullptr;
    QTimer* m_sidebarTimer = nullptr;
    int m_sidebarWidth = 244;
    bool m_sidebarShown = false;
    qint64 m_sidebarHideAt = 0;
    QWidget* m_mainArea = nullptr;
    Toolbar* m_toolbar = nullptr;
    BookmarksBar* m_bookmarksBar = nullptr;
    FindBar* m_findBar = nullptr;
    QSplitter* m_viewSplit = nullptr;
    QStackedWidget* m_viewStack = nullptr;
    QStackedWidget* m_splitStack = nullptr;
    BrowserTab* m_splitLeft = nullptr;
    BrowserTab* m_splitRight = nullptr;
    DownloadBar* m_downloadBar = nullptr;
    DownloadsPanel* m_downloadsPanel = nullptr;
    ExtensionsPanel* m_extensionsPanel = nullptr;
    ExtensionPopup* m_extensionPopup = nullptr;
    SettingsPanel* m_settingsPanel = nullptr;
    BrowserPromptPanel* m_embeddedPrompt = nullptr;
    SplashOverlay* m_splash = nullptr;
    QHash<BrowserTab*, QPointer<QWebEngineView>> m_devTools;
    QLabel* m_toast = nullptr;
    QGraphicsOpacityEffect* m_toastFx = nullptr;
    QTimer* m_toastTimer = nullptr;
    QLabel* m_zoomPill = nullptr;
    QGraphicsOpacityEffect* m_zoomFx = nullptr;
    QTimer* m_zoomTimer = nullptr;
    QTimer* m_memoryTimer = nullptr;
    QTimer* m_sessionTimer = nullptr;

    QList<QWidget*> m_resizeHandles;

    bool m_findOpen = false;
    bool m_downloadDismissed = false;
    bool m_mediaFullScreen = false;
    bool m_wasMaximizedBeforeFullScreen = false;
};
