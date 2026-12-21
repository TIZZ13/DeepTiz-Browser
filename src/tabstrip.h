#pragma once

#include <QAbstractButton>
#include <QHash>
#include <QIcon>
#include <QList>
#include <QSet>
#include <QTimer>
#include <QVariantAnimation>
#include <QWidget>

class Theme;

class TabItem : public QWidget
{
    Q_OBJECT
public:
    explicit TabItem(Theme* theme, QWidget* parent = nullptr);

    void setTitle(const QString& title);
    void setIcon(const QIcon& icon);
    void setLoading(bool loading);
    void setActive(bool active);
    bool isActive() const { return m_active; }
    void setSplit(bool split);
    bool isSplit() const { return m_split; }
    void setPinned(bool pinned);
    bool isPinned() const { return m_pinned; }
    void playAppear();
    void setDragVisual(bool dragging);
    void setVertical(bool vertical);

    QSize sizeHint() const override { return QSize(180, 36); }
    QSize minimumSizeHint() const override { return QSize(26, 36); }

signals:
    void activateRequested();
    void closeRequested();
    void contextMenuRequested(const QPoint& globalPos);
    void dragStarted(TabItem* item);
    void dragMoved(TabItem* item, const QPoint& globalPos);
    void dragFinished(TabItem* item, const QPoint& globalPos);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;

private:
    QRectF closeRect() const;
    bool closeVisible() const;
    void animateTo(QVariantAnimation* anim, qreal target);

    Theme* m_theme = nullptr;
    QString m_title;
    QIcon m_icon;
    bool m_loading = false;
    bool m_active = false;
    bool m_split = false;
    bool m_pinned = false;
    bool m_hover = false;
    bool m_closeHover = false;
    bool m_pressedOnClose = false;
    bool m_pressPending = false;
    bool m_dragging = false;
    bool m_dragVisual = false;
    bool m_vertical = false;
    QPoint m_pressGlobal;
    qreal m_appearT = 1.0;
    QVariantAnimation* m_appearAnim = nullptr;
    qreal m_hoverT = 0.0;
    qreal m_activeT = 0.0;
    qreal m_closeT = 0.0;
    int m_spin = 0;
    QTimer* m_spinTimer = nullptr;
    QVariantAnimation* m_hoverAnim = nullptr;
    QVariantAnimation* m_activeAnim = nullptr;
    QVariantAnimation* m_closeAnim = nullptr;
};

class FolderItem : public QWidget
{
    Q_OBJECT
public:
    explicit FolderItem(Theme* theme, const QString& title, QWidget* parent = nullptr);

    void setTitle(const QString& title);
    QString title() const { return m_title; }
    void setCollapsed(bool collapsed);
    bool isCollapsed() const { return m_collapsed; }
    void setCount(int count);
    void setActive(bool active);

    QSize sizeHint() const override { return QSize(142, 36); }
    QSize minimumSizeHint() const override { return QSize(84, 36); }

signals:
    void toggleRequested();
    void contextMenuRequested(const QPoint& globalPos);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    void animateHover(qreal target);

    Theme* m_theme = nullptr;
    QString m_title;
    bool m_collapsed = false;
    bool m_active = false;
    int m_count = 0;
    qreal m_hoverT = 0.0;
    QVariantAnimation* m_hoverAnim = nullptr;
};

class NewTabButton : public QAbstractButton
{
    Q_OBJECT
public:
    explicit NewTabButton(Theme* theme, QWidget* parent = nullptr);

    void setVertical(bool vertical);
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    void animateHover(qreal target);

    Theme* m_theme = nullptr;
    bool m_vertical = false;
    qreal m_hoverT = 0.0;
    QVariantAnimation* m_hoverAnim = nullptr;
};

class TabStrip : public QWidget
{
    Q_OBJECT
public:
    explicit TabStrip(Theme* theme, bool vertical = false, QWidget* parent = nullptr);

    void setVertical(bool vertical);
    bool isVertical() const { return m_vertical; }

    TabItem* addItem(const QString& title, const QIcon& icon = QIcon(), bool loading = false);
    void removeItem(TabItem* item);
    TabItem* itemAt(int index) const;
    const QList<TabItem*>& items() const { return m_items; }
    bool canMoveItem(TabItem* item, int delta) const;
    void moveItemStep(TabItem* item, int delta);
    int count() const { return m_items.size(); }
    int currentIndex() const { return m_currentIndex; }
    void setCurrentIndex(int index);

    FolderItem* addFolder(const QString& title);
    void removeFolder(FolderItem* folder);
    void setFolderTitle(FolderItem* folder, const QString& title);
    void setFolderCollapsed(FolderItem* folder, bool collapsed);
    void setItemPinned(TabItem* item, bool pinned);
    bool isItemPinned(TabItem* item) const;
    void setItemFolder(TabItem* item, FolderItem* folder);
    FolderItem* folderOf(TabItem* item) const;
    QList<FolderItem*> folders() const { return m_folders; }
    QList<TabItem*> itemsInFolder(FolderItem* folder) const;

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

signals:
    void newTabRequested();
    void tabActivated(TabItem* item);
    void tabCloseRequested(TabItem* item);
    void itemsReordered();
    void tabContextMenuRequested(TabItem* item, const QPoint& globalPos);
    void folderContextMenuRequested(FolderItem* folder, const QPoint& globalPos);
    void folderToggled(FolderItem* folder);

protected:
    void resizeEvent(QResizeEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    void relayout();
    int verticalRequiredHeight() const;
    QList<TabItem*> siblingsOf(TabItem* item) const;
    int insertionIndexAt(TabItem* item, const QPoint& localCenter, QRectF* indicator) const;
    void setAnimatedGeometry(QWidget* w, const QRect& target, const QHash<QWidget*, QRect>& oldGeos);
    void onItemDragStarted(TabItem* item);
    void onItemDragMoved(TabItem* item, const QPoint& globalPos);
    void onItemDragFinished(TabItem* item, const QPoint& globalPos);

    Theme* m_theme = nullptr;
    bool m_vertical = false;
    QList<TabItem*> m_items;
    QList<FolderItem*> m_folders;
    QHash<TabItem*, FolderItem*> m_itemFolders;
    QSet<TabItem*> m_pinned;
    int m_currentIndex = -1;
    NewTabButton* m_newButton = nullptr;
    QList<int> m_layoutSlots;
    TabItem* m_dragItem = nullptr;
    QPoint m_dragGrab;
    int m_dragInsertIndex = -1;
    QRectF m_dragIndicator;
    bool m_animateLayout = false;
    QHash<QWidget*, QVariantAnimation*> m_geomAnims;
};
