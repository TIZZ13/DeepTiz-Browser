#pragma once
#include <QWidget>
#include <QList>
#include "passwordvault.h"

class AppCore;
class BrowserWindow;
class QVBoxLayout;
class QLabel;
class QLineEdit;
class QCheckBox;

class PasswordSettingsPage : public QWidget {
    Q_OBJECT
public:
    PasswordSettingsPage(AppCore* core, BrowserWindow* owner, QWidget* parent = nullptr);
    void activate();
    void deactivate();
    void maskAll();
    void refreshTheme();
signals:
    void backRequested();
protected:
    bool eventFilter(QObject* object, QEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    void showEvent(QShowEvent* event) override;
private:
    void renderRows();
    void clearRows();
    void showStatus(const QString& text);
    bool available() const;
    AppCore* m_core;
    BrowserWindow* m_owner;
    dt::PasswordVault* m_vault;
    QVBoxLayout* m_rows;
    QLabel* m_status;
    QLabel* m_count;
    QLineEdit* m_search;
    QCheckBox* m_enabled;
    QCheckBox* m_autofill;
    QList<dt::LoginSummary> m_entries;
    int m_limit = 32;
    bool m_active = false;
    bool m_loaded = false;
};
