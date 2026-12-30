#include "passwordsettings.h"
#include "appcore.h"
#include "browserwindow.h"
#include "browserprompt.h"
#include "icons.h"
#include "settings.h"
#include "theme.h"
#include "i18n.h"
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QCryptographicHash>
#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMimeData>
#include <QPainter>
#include <QShowEvent>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QTimer>
#include <QToolButton>
#include <QUuid>
#include <QVBoxLayout>
#include <algorithm>

namespace {
const QString kMasked = QStringLiteral("••••••••••");
const char kClipboardToken[] = "application/x-deeptiz-secret-copy";
QString localText(const char* ru) { return I18n::t(QString::fromUtf8(ru)); }
QLabel* textLabel(const QString& text,QWidget* parent,const QString& name={})
{
    auto* label = new QLabel(text,parent);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    if(!name.isEmpty())label->setObjectName(name);
    return label;
}
QToolButton* iconButton(const QString& name,const QString& tooltip,const ThemeColors& c,QWidget* parent)
{
    auto* button = new QToolButton(parent);
    button->setObjectName(QStringLiteral("pwdIconButton"));
    button->setIcon(Icons::icon(name,c.muted,c.text,16));
    button->setIconSize(QSize(16,16));button->setFixedSize(32,32);
    button->setToolTip(tooltip);button->setAccessibleName(tooltip);
    button->setCursor(Qt::PointingHandCursor);
    button->setAutoRaise(false);
    return button;
}
bool copyToClipboard(const QString& value,bool sensitive)
{
    if(value.isEmpty())return false;
    auto* clipboard=QApplication::clipboard();
    if(!clipboard)return false;
    auto* mime=new QMimeData;
    mime->setText(value);
    // Offer the standard UTF-8 target explicitly for native Wayland and
    // XWayland consumers, in addition to Qt's text/plain representation.
#ifdef Q_OS_LINUX
    mime->setData(QStringLiteral("text/plain;charset=utf-8"),value.toUtf8());
#endif
    if(!sensitive){
        clipboard->setMimeData(mime,QClipboard::Clipboard);
        return clipboard->text(QClipboard::Clipboard)==value;
    }
    // Ask supported clipboard histories not to persist or synchronize secrets.
    mime->setData(QStringLiteral("x-kde-passwordManagerHint"),QByteArrayLiteral("secret"));
#ifdef Q_OS_WIN
    mime->setData(QStringLiteral("application/x-qt-windows-mime;value=\"ExcludeClipboardContentFromMonitorProcessing\""),QByteArray(4,'\0'));
    mime->setData(QStringLiteral("application/x-qt-windows-mime;value=\"CanIncludeInClipboardHistory\""),QByteArray(4,'\0'));
    mime->setData(QStringLiteral("application/x-qt-windows-mime;value=\"CanUploadToCloudClipboard\""),QByteArray(4,'\0'));
#endif
    const QByteArray token=QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
    mime->setData(QLatin1String(kClipboardToken),token);
    const QByteArray hash=QCryptographicHash::hash(value.toUtf8(),QCryptographicHash::Sha256);
    clipboard->setMimeData(mime,QClipboard::Clipboard);
    if(clipboard->text(QClipboard::Clipboard)!=value)return false;
    // Compare the identity of our item as well as its content, then clear it.
    // Do not touch the user's clipboard if they copied something else.
    QTimer::singleShot(90000,qApp,[token,hash]{
        auto* cb=QApplication::clipboard();
        const auto* data=cb->mimeData(QClipboard::Clipboard);
        if(data && data->data(QLatin1String(kClipboardToken))==token &&
            QCryptographicHash::hash(data->text().toUtf8(),QCryptographicHash::Sha256)==hash)
            cb->clear(QClipboard::Clipboard);
    });
    return true;
}
void copyFeedback(QToolButton* button,Theme* theme,bool success)
{
    const QString tip=button->accessibleName();
    const auto& c=theme->colors();
    button->setIcon(Icons::icon(success?QStringLiteral("check"):QStringLiteral("copy"),c.muted,c.text,16));
    button->setToolTip(success?localText("Скопировано. Вставить: Ctrl+V"):localText("Не удалось скопировать. Повторите."));
    // Restart the existing feedback timer on repeated clicks.
    auto* timer=button->findChild<QTimer*>(QStringLiteral("pwdCopyFeedback"));
    if(!timer){
        timer=new QTimer(button);timer->setObjectName(QStringLiteral("pwdCopyFeedback"));timer->setSingleShot(true);
        QObject::connect(timer,&QTimer::timeout,button,[button,theme,tip]{
            const auto& colors=theme->colors();
            button->setIcon(Icons::icon(QStringLiteral("copy"),colors.muted,colors.text,16));
            button->setToolTip(tip);
        });
    }
    timer->start(2000);
}
// Paint a compact native switch, matching the glass settings toggles,
// while retaining QCheckBox keyboard and accessibility behavior.
class PasswordToggle : public QCheckBox {
public:
    PasswordToggle(const QString& text, Theme* theme, QWidget* parent)
        :QCheckBox(text,parent),m_theme(theme){setCursor(Qt::PointingHandCursor);}
    QSize sizeHint() const override {
        return QSize(fontMetrics().horizontalAdvance(text())+48,30);
    }
    QSize minimumSizeHint() const override { return QSize(100,30); }
protected:
    bool hitButton(const QPoint& pos) const override {return rect().contains(pos);}
    void paintEvent(QPaintEvent*) override {
        const auto& c=m_theme->colors();
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing,true);
        const QRectF track(width()-34, (height()-18)*0.5, 32,18);
        QColor edge=c.border,background=isChecked()?c.accent:c.surfaceAlt;
        if(!isEnabled()){background.setAlpha(90);edge.setAlpha(16);}
        p.setPen(QPen(edge,1));p.setBrush(background);p.drawRoundedRect(track,9,9);
        QColor knob=isChecked()?c.text:c.muted;
        if(!isEnabled())knob.setAlpha(100);
        p.setPen(Qt::NoPen);p.setBrush(knob);
        const qreal x=isChecked()?track.right()-15:track.left()+3;
        p.drawEllipse(QRectF(x,track.top()+3,12,12));
        p.setPen(isEnabled()?c.text:c.muted);
        const QRect label(1,0,qMax(0,width()-45),height());
        p.drawText(label,Qt::AlignVCenter|Qt::AlignLeft,fontMetrics().elidedText(text(),Qt::ElideRight,label.width()));
        if(hasFocus()){p.setBrush(Qt::NoBrush);p.setPen(QPen(c.accent,1));p.drawRoundedRect(QRectF(rect()).adjusted(0.5,0.5,-0.5,-0.5),6,6);}
    }
private:
    Theme* m_theme;
};
QString qssRgba(const QColor& color)
{
    return QStringLiteral("rgba(%1,%2,%3,%4)").arg(color.red()).arg(color.green()).arg(color.blue()).arg(color.alpha());
}
class PasswordCard : public QFrame {
public:
    PasswordCard(AppCore* core,const dt::LoginSummary& entry,QWidget* parent,
                 std::function<void(QString)> status,std::function<void()> remove,
                 std::function<bool()> allowed)
        :QFrame(parent),m_core(core),m_entry(entry),m_allowed(std::move(allowed))
    {
        const auto& c=core->theme()->colors();
        setObjectName(QStringLiteral("passwordCard"));
        auto* root=new QVBoxLayout(this);root->setContentsMargins(12,10,12,10);root->setSpacing(8);
        auto* header=new QHBoxLayout;header->setSpacing(9);
        auto* icon=new QLabel(this);icon->setObjectName(QStringLiteral("pwdSiteIcon"));icon->setFixedSize(32,32);icon->setAlignment(Qt::AlignCenter);
        QIcon favicon=core->faviconForUrl(entry.origin);
        icon->setPixmap(favicon.isNull()?Icons::pixmap(QStringLiteral("globe"),18,c.muted):favicon.pixmap(QSize(22,22)));
        header->addWidget(icon);
        auto* host=textLabel(entry.origin,this,QStringLiteral("pwdSite"));host->setToolTip(entry.origin);
        host->setAccessibleName(localText("Сайт"));header->addWidget(host,1);
        auto* deleteButton=iconButton(QStringLiteral("trash"),localText("Удалить аккаунт"),c,this);
        deleteButton->setObjectName(QStringLiteral("pwdDelete"));
        header->addWidget(deleteButton);
        root->addLayout(header);
        auto addField=[&](const QString& name,const QString& value,const QString& objectName){
            auto* section=new QVBoxLayout;section->setSpacing(3);
            auto* title=textLabel(name,this,QStringLiteral("pwdFieldCaption"));section->addWidget(title);
            auto* line=new QHBoxLayout;line->setSpacing(5);
            auto* field=textLabel(value,this,objectName);
            field->setMinimumHeight(34);field->setContentsMargins(9,4,9,4);field->setAccessibleName(name);
            line->addWidget(field,1);section->addLayout(line);root->addLayout(section);
            return std::pair<QLabel*,QHBoxLayout*>{field,line};
        };
        auto [userLabel,userLine]=addField(localText("Логин"),entry.user,QStringLiteral("pwdLogin"));
        auto* copyLogin=iconButton(QStringLiteral("copy"),localText("Скопировать логин"),c,this);
        copyLogin->setObjectName(QStringLiteral("pwdCopyLogin"));userLine->addWidget(copyLogin);
        auto [password,passLine]=addField(localText("Пароль"),kMasked,QStringLiteral("pwdPassword"));
        m_password=password;
        // Never put the secret in a hidden widget, tooltip or metadata.
        m_eye=iconButton(QStringLiteral("eye"),localText("Показать пароль"),c,this);
        m_eye->setObjectName(QStringLiteral("pwdReveal"));m_eye->setCheckable(true);
        auto* copyPassword=iconButton(QStringLiteral("copy"),localText("Скопировать пароль"),c,this);
        copyPassword->setObjectName(QStringLiteral("pwdCopyPassword"));
        passLine->addWidget(m_eye);passLine->addWidget(copyPassword);
        auto* hideTimer=new QTimer(this);hideTimer->setSingleShot(true);hideTimer->setInterval(30000);
        connect(hideTimer,&QTimer::timeout,this,[this]{mask();});
        connect(m_eye,&QToolButton::toggled,this,[this,hideTimer](bool show){
            if(!show || !m_allowed()){mask();hideTimer->stop();return;}
            const QString secret=m_core->passwords()->managerPassword(m_entry.origin,m_entry.user);
            if(secret.isEmpty()){mask();return;}
            m_password->setText(secret);
            m_eye->setIcon(Icons::icon(QStringLiteral("eye-off"),m_core->theme()->colors().muted,m_core->theme()->colors().text,16));
            m_eye->setToolTip(localText("Скрыть пароль"));m_eye->setAccessibleName(localText("Скрыть пароль"));
            hideTimer->start();
        });
        connect(copyLogin,&QToolButton::clicked,this,[this,status,copyLogin]{
            if(!m_allowed())return;
            const bool ok=copyToClipboard(m_entry.user,false);
            copyFeedback(copyLogin,m_core->theme(),ok);
            status(ok?localText("Логин скопирован. Вставить: Ctrl+V"):localText("Не удалось скопировать логин. Повторите."));
        });
        connect(copyPassword,&QToolButton::clicked,this,[this,status,copyPassword]{
            if(!m_allowed())return;
            const QString secret=m_core->passwords()->managerPassword(m_entry.origin,m_entry.user);
            const bool ok=copyToClipboard(secret,true);
            copyFeedback(copyPassword,m_core->theme(),ok);
            status(ok?localText("Пароль скопирован. Вставить: Ctrl+V. Буфер очистится через 90 секунд."):localText("Не удалось скопировать пароль. Повторите."));
        });
        connect(deleteButton,&QToolButton::clicked,this,[this,remove]{if(m_allowed())remove();});
    }
    void mask(){
        QSignalBlocker block(m_eye);
        m_eye->setChecked(false);m_password->setText(kMasked);
        const auto& c=m_core->theme()->colors();
        m_eye->setIcon(Icons::icon(QStringLiteral("eye"),c.muted,c.text,16));
        m_eye->setToolTip(localText("Показать пароль"));m_eye->setAccessibleName(localText("Показать пароль"));
    }
private:
    AppCore* m_core;
    dt::LoginSummary m_entry;
    std::function<bool()> m_allowed;
    QLabel* m_password=nullptr;
    QToolButton* m_eye=nullptr;
};
}
PasswordSettingsPage::PasswordSettingsPage(AppCore* core,BrowserWindow* owner,QWidget* parent)
    :QWidget(parent),m_core(core),m_owner(owner),m_vault(core->passwords())
{
    setObjectName(QStringLiteral("passwordSettingsPage"));
    auto* root=new QVBoxLayout(this);root->setContentsMargins(14,12,14,12);root->setSpacing(10);
    auto* nav=new QHBoxLayout;nav->setSpacing(7);
    auto* back=new QPushButton(Icons::icon(QStringLiteral("arrow-left"),core->theme()->colors().muted,core->theme()->colors().text,15),localText("Настройки"),this);
    back->setObjectName(QStringLiteral("pwdBack"));nav->addWidget(back);nav->addStretch();
    auto* badge=textLabel(localText("Защищённое хранилище"),this,QStringLiteral("pwdBadge"));badge->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Preferred);nav->addWidget(badge);
    root->addLayout(nav);
    auto* title=textLabel(localText("Пароли и логины"),this,QStringLiteral("pwdTitle"));root->addWidget(title);
    auto* desc=textLabel(localText("Управляйте сохранёнными аккаунтами. Пароли скрываются при уходе из раздела."),this,QStringLiteral("pwdMuted"));root->addWidget(desc);
    auto* prefs=new QFrame(this);prefs->setObjectName(QStringLiteral("passwordCard"));
    auto* prefsLayout=new QVBoxLayout(prefs);prefsLayout->setContentsMargins(12,8,12,8);prefsLayout->setSpacing(6);
    m_enabled=new PasswordToggle(localText("Предлагать сохранение паролей"),core->theme(),prefs);
    m_autofill=new PasswordToggle(localText("Автоматически заполнять поля входа"),core->theme(),prefs);
    prefsLayout->addWidget(m_enabled);prefsLayout->addWidget(m_autofill);root->addWidget(prefs);
    m_search=new QLineEdit(this);m_search->setObjectName(QStringLiteral("pwdSearch"));m_search->setPlaceholderText(localText("Поиск по сайту или логину"));m_search->setClearButtonEnabled(true);root->addWidget(m_search);
    m_count=textLabel(QString(),this,QStringLiteral("pwdMuted"));root->addWidget(m_count);
    auto* scroll=new QScrollArea(this);scroll->setObjectName(QStringLiteral("pwdScroll"));scroll->setFrameShape(QFrame::NoFrame);scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto* content=new QWidget(scroll);content->setObjectName(QStringLiteral("pwdRows"));m_rows=new QVBoxLayout(content);
    m_rows->setContentsMargins(0,0,5,0);m_rows->setSpacing(10);scroll->setWidget(content);
    root->addWidget(scroll,1);
    m_status=textLabel(QString(),this,QStringLiteral("pwdStatus"));root->addWidget(m_status);
    connect(back,&QPushButton::clicked,this,&PasswordSettingsPage::backRequested);
    connect(m_search,&QLineEdit::textChanged,this,[this]{m_limit=32;renderRows();});
    connect(m_enabled,&QCheckBox::toggled,this,[this](bool on){if(!available())return;m_core->settings()->setValue(QStringLiteral("passwordManagerEnabled"),on);m_autofill->setEnabled(on);});
    connect(m_autofill,&QCheckBox::toggled,this,[this](bool on){if(available())m_core->settings()->setValue(QStringLiteral("passwordAutofill"),on);});
    connect(m_vault,&dt::PasswordVault::entriesChanged,this,[this]{if(!available())return;m_entries=m_vault->managerEntries();renderRows();});
    if(m_owner)m_owner->installEventFilter(this);
    connect(qApp,&QGuiApplication::applicationStateChanged,this,[this](Qt::ApplicationState state){if(state!=Qt::ApplicationActive)maskAll();});
    refreshTheme();
}
bool PasswordSettingsPage::available() const {return m_active && m_owner && !m_owner->isPrivate() && isVisible();}
void PasswordSettingsPage::showStatus(const QString& text){m_status->setText(text);}
void PasswordSettingsPage::activate()
{
    if(!m_owner || m_owner->isPrivate())return;
    m_active=true;m_loaded=false;m_limit=32;
    {QSignalBlocker first(m_enabled),second(m_autofill);m_enabled->setChecked(m_vault->enabled());m_autofill->setChecked(m_core->settings()->flag(QStringLiteral("passwordAutofill")));m_autofill->setEnabled(m_vault->enabled());}
    {QSignalBlocker block(m_search);m_search->clear();}
    clearRows();m_count->clear();
    showStatus(localText("Открываю защищённое хранилище…"));
    const QPointer<PasswordSettingsPage> guard(this);
    m_vault->load([guard](bool ok){
        if(!guard || !guard->available())return;
        guard->m_loaded=ok;
        guard->m_entries=ok?guard->m_vault->managerEntries():QList<dt::LoginSummary>{};
        guard->showStatus(ok?QString():localText("Не удалось открыть хранилище. Разблокируйте системный кошелёк и повторите."));
        guard->renderRows();
    });
}
void PasswordSettingsPage::deactivate()
{
    m_active=false;m_loaded=false;maskAll();m_entries.clear();clearRows();m_status->clear();
}
void PasswordSettingsPage::hideEvent(QHideEvent* e)
{
    deactivate();QWidget::hideEvent(e);
}
void PasswordSettingsPage::showEvent(QShowEvent* e)
{
    QWidget::showEvent(e);
    QTimer::singleShot(0,this,[this]{if(!m_active && isVisible())activate();});
}
bool PasswordSettingsPage::eventFilter(QObject* object,QEvent* event)
{
    if(object==m_owner && event->type()==QEvent::WindowDeactivate)maskAll();
    return QWidget::eventFilter(object,event);
}
void PasswordSettingsPage::maskAll()
{
    for(int i=0;i<m_rows->count();++i)
        if(auto* card=dynamic_cast<PasswordCard*>(m_rows->itemAt(i)->widget()))card->mask();
}
void PasswordSettingsPage::clearRows()
{
    while(auto* item=m_rows->takeAt(0)){
        if(auto* w=item->widget()){w->hide();w->deleteLater();}
        delete item;
    }
}
void PasswordSettingsPage::renderRows()
{
    if(!available())return;
    maskAll();clearRows();
    if(!m_loaded){
        auto* retry=new QPushButton(localText("Повторить"),this);
        connect(retry,&QPushButton::clicked,this,&PasswordSettingsPage::activate);m_rows->addWidget(retry);m_rows->addStretch();return;
    }
    auto entries=m_entries;
    std::sort(entries.begin(),entries.end(),[](const auto& a,const auto& b){const int cmp=a.origin.compare(b.origin,Qt::CaseInsensitive);return cmp!=0?cmp<0:a.user.compare(b.user,Qt::CaseInsensitive)<0;});
    const QString query=m_search->text().trimmed();
    if(!query.isEmpty())entries.removeIf([&](const auto& e){return !e.origin.contains(query,Qt::CaseInsensitive)&&!e.user.contains(query,Qt::CaseInsensitive);});
    m_count->setText(localText("Сохранённые аккаунты")+QStringLiteral(" · %1").arg(entries.size()));
    const int limit=qMin(m_limit,int(entries.size()));
    for(int i=0;i<limit;++i){
        const auto entry=entries.at(i);
        auto* card=new PasswordCard(m_core,entry,this,[this](QString text){showStatus(text);},[this,entry]{
            if(!available())return;
            maskAll();
            EmbeddedPrompt prompt;
            prompt.title=localText("Удалить сохранённый аккаунт?");
            prompt.origin=entry.origin;prompt.account=entry.user;
            prompt.detail=localText("DeepTiz больше не будет заполнять эти данные.");
            prompt.primary=localText("Удалить");prompt.secondary=localText("Отмена");prompt.danger=true;
            const QPointer<PasswordSettingsPage> guard(this);
            m_owner->showEmbeddedPrompt(prompt,this,[guard,entry](bool accepted,const QString&){
                if(!guard||!accepted||!guard->available())return;
                guard->m_vault->removeLogin(entry.origin,entry.user,[guard](bool ok){if(guard&&guard->available())guard->showStatus(ok?localText("Аккаунт удалён"):localText("Не удалось удалить аккаунт. Повторите попытку."));});
            });
        },[this]{return available();});
        m_rows->addWidget(card);
    }
    if(entries.isEmpty()){
        auto* empty=textLabel(query.isEmpty()?localText("Пока нет сохранённых аккаунтов. После входа на сайт DeepTiz предложит сохранить данные."):localText("Ничего не найдено."),this,QStringLiteral("pwdMuted"));
        empty->setMinimumHeight(72);m_rows->addWidget(empty);
    }
    if(entries.size()>limit){
        auto* more=new QPushButton(localText("Показать ещё"),this);
        connect(more,&QPushButton::clicked,this,[this]{m_limit+=32;renderRows();});m_rows->addWidget(more);
    }
    m_rows->addStretch();
}
void PasswordSettingsPage::refreshTheme()
{
    const auto& c=m_core->theme()->colors();
    setStyleSheet(QStringLiteral(
        "QWidget#passwordSettingsPage,QWidget#pwdRows,QScrollArea#pwdScroll {background: transparent; border: none;}"
        "QFrame#passwordCard {background: %1; border: 1px solid %2; border-radius: 12px;}"
        "QLabel {background: transparent; color: %3; border: none;}"
        "QLabel#pwdTitle {font-size: 19px; font-weight: 600;}"
        "QLabel#pwdMuted,QLabel#pwdStatus,QLabel#pwdFieldCaption {color: %4; font-size: 12px;}"
        "QLabel#pwdSite {font-size: 13px; font-weight: 600;}"
        "QLabel#pwdSiteIcon {background: %5; border-radius: 9px;}"
        "QLabel#pwdLogin,QLabel#pwdPassword,QLineEdit#pwdSearch {background: %5; border: 1px solid %2; border-radius: 8px; color: %3;}"
        "QLineEdit#pwdSearch {padding: 7px 10px;}"
        "QLabel#pwdBadge {background: %5; border: 1px solid %2; border-radius: 9px; padding: 5px 8px; font-size: 11px; color: %4;}"
        "QToolButton {background: rgba(255,255,255,0.055); border: 1px solid %2; border-radius: 8px;}"
        "QToolButton:hover {background: rgba(255,255,255,0.11);}"
        "QToolButton:checked {border-color: %6;}"
        "QPushButton {min-width: 0; border-radius: 8px; padding: 6px 10px;}"
    ).arg(qssRgba(c.surface),qssRgba(c.border),c.text.name(),c.muted.name(),c.bgDeep.name(),c.accent.name()));
    if(available())renderRows();
}
