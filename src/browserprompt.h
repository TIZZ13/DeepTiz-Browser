#pragma once
#include <QFrame>
#include <QPointer>
#include <QStringList>
#include <functional>
class AppCore;
class QVBoxLayout;
class QListWidget;
class QPushButton;
class QToolButton;

struct EmbeddedPrompt {
    QString title;
    QString origin;
    QString account;
    QString detail;
    QString primary;
    QString secondary;
    QStringList choices;
    bool passwordMask = false;
    bool danger = false;
};
using EmbeddedPromptCallback = std::function<void(bool, const QString&)>;

// Browser-owned chrome, never a separate platform window or website DOM.
class BrowserPromptPanel : public QFrame {
    Q_OBJECT
public:
    BrowserPromptPanel(AppCore* core, QWidget* parent);
    void present(const EmbeddedPrompt& request, QObject* scope, EmbeddedPromptCallback callback);
    void dismiss();
    void reposition(int top);
    void refreshTheme();
    QObject* scope() const { return m_scope.data(); }
protected:
    bool eventFilter(QObject* object,QEvent* event) override;
private:
    void finish(bool accepted);
    void clearContent();
    AppCore* m_core;
    QVBoxLayout* m_layout;
    QListWidget* m_choices = nullptr;
    QPointer<QObject> m_scope;
    QMetaObject::Connection m_scopeConnection;
    EmbeddedPromptCallback m_callback;
};
