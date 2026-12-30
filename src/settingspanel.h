#pragma once

#include <QPointer>
#include <QWidget>

class AppCore;
class BrowserWindow;
class Theme;
class QWebEngineView;
class QWebEnginePage;
class QFrame;
class QPropertyAnimation;
class QVBoxLayout;
class PasswordSettingsPage;

/*
 * Боковая выезжающая справа панель настроек (в духе боковых панелей Zen).
 * Внутри — отдельное представление deeptiz://settings, текущая вкладка
 * остаётся на месте и не теряет состояние.
 */
class SettingsPanel : public QWidget
{
    Q_OBJECT
public:
    SettingsPanel(AppCore* core, BrowserWindow* owner, QWidget* parent = nullptr);
    ~SettingsPanel() override;

    void open(const QString& section = QString());
    void closeAnimated();
    bool isClosing() const { return m_closing; }
    void refreshTheme();
    void refreshLanguage();
    void applyFontUpdate(const QString& js);
    void applyTypingUpdate(const QString& js);
    void syncGeometry(bool animate = false);

signals:
    void closed();

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    int panelWidth() const;
    QPoint targetPoint() const;
    QPoint hiddenPoint() const;
    void applySection(const QString& section);
    void stopAnim();

    AppCore* m_core = nullptr;
    BrowserWindow* m_owner = nullptr;
    QVBoxLayout* m_root = nullptr;
    PasswordSettingsPage* m_passwords = nullptr;
    QWebEngineView* m_view = nullptr;
    QWebEnginePage* m_page = nullptr;
    QFrame* m_header = nullptr;
    QPointer<QPropertyAnimation> m_anim;
    QString m_pendingSection;
    bool m_loaded = false;
    bool m_closing = false;
    bool m_closingSignalPending = false;
};
