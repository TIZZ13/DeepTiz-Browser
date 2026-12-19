#pragma once

#include "downloadmanager.h"

#include <QPointer>
#include <QTimer>
#include <QWidget>

class Theme;
class QLabel;
class QVBoxLayout;
class QScrollArea;
class QFrame;
class QHideEvent;
class QPropertyAnimation;
class QGraphicsOpacityEffect;

/*
 * Панель загрузок в духе Firefox: открывается по клику на иконку загрузок
 * в панели навигации, показывает активные и недавние загрузки с прогрессом,
 * паузой/продолжением, отменой, открытием файла и очисткой списка.
 */
class DownloadsPanel : public QWidget
{
    Q_OBJECT
public:
    explicit DownloadsPanel(Theme* theme, DownloadManager* manager, QWidget* parent = nullptr);

    void popupAt(QWidget* anchor);
    void closeAnimated();
    bool isClosing() const { return m_closing; }
    void refresh();
    void placeNearAnchor();
    QPoint targetPos() const;

signals:
    void downloadsPageRequested();
    void openDownloadsFolderRequested();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    void rebuild();
    QWidget* createRow(const DownloadItem& item);
    void scheduleRefresh();
    void stopAnim();
    void clearOpacityFx();

    Theme* m_theme = nullptr;
    DownloadManager* m_manager = nullptr;
    QFrame* m_panel = nullptr;
    QLabel* m_countPill = nullptr;
    QLabel* m_emptyTitle = nullptr;
    QScrollArea* m_scroll = nullptr;
    QWidget* m_listInner = nullptr;
    QVBoxLayout* m_listLayout = nullptr;
    QWidget* m_empty = nullptr;
    QTimer* m_refreshTimer = nullptr;
    QGraphicsOpacityEffect* m_opacityFx = nullptr;
    QPointer<QWidget> m_anchor;
    QPointer<QPropertyAnimation> m_posAnim;
    QPointer<QPropertyAnimation> m_opacityAnim;
    bool m_appFilter = false;
    bool m_closing = false;
};
