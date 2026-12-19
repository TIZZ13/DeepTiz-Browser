#pragma once

#include <QDialog>
#include <QIcon>
#include <QList>
#include <QString>
#include <functional>

class QLineEdit;
class QListWidget;
class QLabel;
class Theme;

struct PaletteEntry {
    QString kind;
    QString title;
    QString subtitle;
    QString searchText;
    QIcon icon;
    std::function<void()> action;
};

/*
 * Командная палитра в духе Zen / Raycast: быстрый поиск по открытым
 * вкладкам, закладкам, истории и действиям браузера с клавиатуры (Ctrl+K).
 */
class CommandPalette : public QDialog
{
    Q_OBJECT
public:
    explicit CommandPalette(Theme* theme, QWidget* parent = nullptr);

    void setEntries(QList<PaletteEntry> entries);
    void setQueryHandler(std::function<QList<PaletteEntry>(const QString&)> handler);
    std::function<void()> takeAction();

    int execAnimated(const QString& initialQuery = QString());

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void showEvent(QShowEvent* event) override;

private:
    struct Row {
        PaletteEntry entry;
    };

    void refresh();
    void chooseRow(int row);
    void moveSelection(int delta);

    Theme* m_theme = nullptr;
    QLineEdit* m_edit = nullptr;
    QListWidget* m_list = nullptr;
    QLabel* m_empty = nullptr;
    QLabel* m_hint = nullptr;
    QList<PaletteEntry> m_entries;
    QList<PaletteEntry> m_visible;
    std::function<QList<PaletteEntry>(const QString&)> m_queryHandler;
    std::function<void()> m_action;
};
