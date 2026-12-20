#pragma once

#include <QPointer>
#include <QWidget>

class AppCore;
class ExtensionPopupPage;
class QFrame;
class QWebEngineProfile;
class QWebEngineView;

class ExtensionPopup : public QWidget
{
    Q_OBJECT
public:
    explicit ExtensionPopup(AppCore* core, QWidget* parent = nullptr);
    ~ExtensionPopup() override;

    void openPage(const QString& id, const QString& page, const QString& title,
                  QWidget* anchor, bool options = false);

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    void applyRoundedState(bool rounded);
    void updateRoundedMask();
    void placeWithinOwner(const QSize& desired);

    AppCore* m_core = nullptr;
    QFrame* m_frame = nullptr;
    QWebEngineProfile* m_profile = nullptr;
    QWebEngineView* m_view = nullptr;
    ExtensionPopupPage* m_page = nullptr;
    QPointer<QWidget> m_anchor;
    bool m_pageRounded = false;
};
