#pragma once

#include <QPointer>
#include <QWidget>

class AppCore;
class QFrame;
class QLabel;
class QScrollArea;
class QVBoxLayout;

class ExtensionsPanel : public QWidget
{
    Q_OBJECT
public:
    explicit ExtensionsPanel(AppCore* core, QWidget* parent = nullptr);

    void popupAt(QWidget* anchor);
    void refresh();

signals:
    void extensionActionRequested(const QString& id, const QString& page,
                                  const QString& title, bool options);
    void manageRequested();
    void installFileRequested();

private:
    AppCore* m_core = nullptr;
    QPointer<QWidget> m_anchor;
    QFrame* m_panel = nullptr;
    QScrollArea* m_scroll = nullptr;
    QWidget* m_list = nullptr;
    QVBoxLayout* m_listLayout = nullptr;
    QLabel* m_empty = nullptr;
};
