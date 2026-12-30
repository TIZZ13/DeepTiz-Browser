#pragma once
#include <QPair>
#include <QIcon>

#include "stores.h"
#include "theme.h"
#include "widgets.h"

#include <QCompleter>
#include <QLineEdit>
#include <QMenu>
#include <QList>
#include <QToolButton>
#include <QUrl>
#include <QVariantAnimation>
#include <QWidget>
#include <functional>

class Theme;
class IconButton;
class PanelWidget;
class DownloadManager;
class QHBoxLayout;
class QLabel;
class QMenu;
class QProgressBar;
class QScrollArea;
class QStringListModel;

class AddressBar : public QWidget
{
    Q_OBJECT
public:
    explicit AddressBar(Theme* theme, QWidget* parent = nullptr);

    void setUrl(const QUrl& url);
    QUrl url() const { return m_url; }
    void setBookmarked(bool bookmarked);
    void setShowFull(bool showFull);
    void setCompact(bool compact);
    void refreshTheme();
    void setSuggestions(const QStringList& items);

    void focusAddress();
    void clearAddressFocus();
    bool isEditing() const { return m_hasFocus; }
    bool hasNavigationDraft() const;

signals:
    void navigateRequested(const QString& text);
    void bookmarkClicked();
    void siteClicked();

protected:
    void paintEvent(QPaintEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void onFocusIn();
    void onFocusOut();
    void updateSiteButton();
    void updateEditStyle();
    void animateFocus(qreal target);
    void applyTextForState();

    Theme* m_theme = nullptr;
    TypingLineEdit* m_edit = nullptr;
    IconButton* m_site = nullptr;
    IconButton* m_star = nullptr;
    QUrl m_url;
    bool m_hasFocus = false;
    bool m_bookmarked = false;
    bool m_showFull = false;
    bool m_compact = false;
    qreal m_borderT = 0.0;
    QVariantAnimation* m_focusAnim = nullptr;
    QCompleter* m_completer = nullptr;
};

class Toolbar : public PanelWidget
{
    Q_OBJECT
public:
    explicit Toolbar(Theme* theme, QWidget* parent = nullptr);

    void setCompact(bool compact);
    void setLoading(bool loading);
    void setProgress(int progress);
    void setCanGoBack(bool can);
    void setCanGoForward(bool can);
    void setHomeVisible(bool visible);
    void setAddress(const QUrl& url, bool bookmarked);
    void setShowFullUrl(bool showFull);
    void focusAddress();
    void clearAddressFocus();
    void refreshTheme();
    void retranslate();
    void setAddressSuggestions(const QStringList& items) { if (m_address) m_address->setSuggestions(items); }
    AddressBar* addressBar() const { return m_address; }
    QWidget* downloadsButton() const { return m_downloads; }
    QWidget* extensionsButton() const { return m_extensions; }
    void setPinnedExtensions(const QList<QPair<QString, QIcon>>& pinned);
    void setDownloadsProgress(int activeCount, qreal progress);

signals:
    void backRequested();
    void forwardRequested();
    void reloadRequested();
    void stopRequested();
    void homeRequested();
    void navigateRequested(const QString& text);
    void bookmarkClicked();
    void siteClicked();
    void downloadsRequested();
    void extensionsRequested();
    void extensionActionRequested(const QString& id);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    void applySizes();
    void updateReloadButton();

    AddressBar* m_address = nullptr;
    IconButton* m_back = nullptr;
    IconButton* m_forward = nullptr;
    IconButton* m_reload = nullptr;
    IconButton* m_home = nullptr;
    IconButton* m_downloads = nullptr;
    IconButton* m_extensions = nullptr;
    QWidget* m_pinnedBox = nullptr;
    QHBoxLayout* m_pinnedLayout = nullptr;
    QList<IconButton*> m_pinnedButtons;
    bool m_loading = false;
    int m_progress = 0;
    bool m_compact = false;
};

class BookmarksBar : public PanelWidget
{
    Q_OBJECT
public:
    explicit BookmarksBar(Theme* theme, QWidget* parent = nullptr);

    void setBookmarks(const QList<Bookmark>& items);
    void setCompact(bool compact);
    void refreshTheme();
    void refreshFavicon(const QString& host);
    void setFaviconProvider(std::function<QIcon(const QString&)> provider) { m_faviconProvider = std::move(provider); }

signals:
    void openRequested(const QString& url, bool newTab);
    void removeRequested(const QString& url);
    void createFolderRequested(const QString& parentId);
    void createSeparatorRequested();
    void separatorNearRequested(const QString& referenceId, bool after);
    void reorderRequested(const QString& id, const QString& parentId, const QString& beforeId);
    void renameRequested(const QString& id);
    void removeItemRequested(const QString& id);
    void addCurrentRequested(const QString& folderId);
    void moveRequested(const QString& id, const QString& parentId);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;

private:
    void rebuild();
    void showFolderMenu(const QString& folderId, const QPoint& globalPos);
    void showEmptyMenu(const QPoint& globalPos);
    QMenu* makeFolderMenu(QWidget* parent, const QString& folderId);
    void buildFolderMenu(QMenu* menu, const QString& folderId, const ThemeColors& c);
    void showItemContextMenu(const QPoint& globalPos, const QString& id);
    void collectFolderTargets(const QString& parentId, const QString& prefix, QList<QPair<QString, QString>>& out) const;
    QPoint m_dragStart;
    QString m_dragId;
    bool m_dragCandidate = false;

    Theme* m_theme = nullptr;
    QList<Bookmark> m_bookmarks;
    QScrollArea* m_scroll = nullptr;
    QWidget* m_inner = nullptr;
    QHBoxLayout* m_innerLayout = nullptr;
    std::function<QIcon(const QString&)> m_faviconProvider;
    bool m_compact = false;
};

class FindBar : public PanelWidget
{
    Q_OBJECT
public:
    explicit FindBar(Theme* theme, QWidget* parent = nullptr);

    void focusEdit();
    void setResult(int total, int active);
    void setCompact(bool compact);
    void refreshTheme();
    QString text() const;

signals:
    void searchRequested(const QString& text, bool backward);
    void closed();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    Theme* m_theme = nullptr;
    TypingLineEdit* m_edit = nullptr;
    QLabel* m_count = nullptr;
    IconButton* m_prev = nullptr;
    IconButton* m_next = nullptr;
    IconButton* m_close = nullptr;
    bool m_compact = false;
};

class DownloadBar : public PanelWidget
{
    Q_OBJECT
public:
    DownloadBar(Theme* theme, DownloadManager* manager, QWidget* parent = nullptr);

    void refresh();
    void setCompact(bool compact);
    void refreshTheme();

signals:
    void dismissed();
    void downloadsPageRequested();

private:
    Theme* m_theme = nullptr;
    DownloadManager* m_manager = nullptr;
    quint32 m_currentId = 0;
    QLabel* m_icon = nullptr;
    QLabel* m_name = nullptr;
    QLabel* m_status = nullptr;
    QProgressBar* m_progress = nullptr;
    IconButton* m_open = nullptr;
    IconButton* m_pause = nullptr;
    IconButton* m_cancel = nullptr;
    QToolButton* m_all = nullptr;
    IconButton* m_close = nullptr;
    bool m_compact = false;
};
