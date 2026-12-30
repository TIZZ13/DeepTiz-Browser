#include "browserprompt.h"
#include "appcore.h"
#include "theme.h"
#include "icons.h"
#include "i18n.h"
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>
#include <QFont>
#include <QEvent>
#include <utility>
namespace {
QString trText(const char* ru){return I18n::t(QString::fromUtf8(ru));}
QString rgba(const QColor& c){return QStringLiteral("rgba(%1,%2,%3,%4)").arg(c.red()).arg(c.green()).arg(c.blue()).arg(c.alpha());}
QLabel* label(const QString& text,QWidget* parent,const QString& id){
    auto* l=new QLabel(text,parent);l->setTextFormat(Qt::PlainText);l->setWordWrap(true);
    l->setObjectName(id);l->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    return l;
}
}
BrowserPromptPanel::BrowserPromptPanel(AppCore* core,QWidget* parent):QFrame(parent),m_core(core)
{
    setObjectName(QStringLiteral("embeddedBrowserPrompt"));
    setAttribute(Qt::WA_StyledBackground,true);
    m_layout=new QVBoxLayout(this);m_layout->setContentsMargins(15,13,15,13);m_layout->setSpacing(9);
    hide();refreshTheme();
}
void BrowserPromptPanel::clearContent()
{
    m_choices=nullptr;
    while(auto* item=m_layout->takeAt(0)){
        if(auto* w=item->widget()){w->hide();w->deleteLater();}
        if(auto* layout=item->layout()){
            while(auto* child=layout->takeAt(0)){if(auto* w=child->widget()){w->hide();w->deleteLater();}delete child;}
        }
        delete item;
    }
}
void BrowserPromptPanel::present(const EmbeddedPrompt& r,QObject* scope,EmbeddedPromptCallback callback)
{
    if(m_callback)dismiss();
    clearContent();
    m_callback=std::move(callback);
    m_scope=scope;
    if(scope){scope->installEventFilter(this);m_scopeConnection=connect(scope,&QObject::destroyed,this,[this]{dismiss();});}
    const auto& c=m_core->theme()->colors();
    auto* header=new QHBoxLayout;header->setSpacing(8);
    auto* icon=new QLabel(this);icon->setFixedSize(24,24);icon->setAlignment(Qt::AlignCenter);
    icon->setPixmap(Icons::pixmap(QStringLiteral("lock"),19,c.muted));
    header->addWidget(icon);
    auto* title=label(r.title,this,QStringLiteral("promptTitle"));header->addWidget(title,1);
    auto* close=new QToolButton(this);close->setObjectName(QStringLiteral("promptClose"));
    close->setIcon(Icons::icon(QStringLiteral("x"),c.muted,c.text,15));close->setFixedSize(27,27);
    close->setToolTip(trText("Закрыть"));close->setAccessibleName(trText("Закрыть"));
    header->addWidget(close);m_layout->addLayout(header);
    connect(close,&QToolButton::clicked,this,&BrowserPromptPanel::dismiss);
    if(!r.origin.isEmpty()){
        auto* site=new QFrame(this);site->setObjectName(QStringLiteral("promptDetails"));
        auto* row=new QHBoxLayout(site);row->setContentsMargins(10,8,10,8);row->setSpacing(9);
        auto* favicon=new QLabel(site);favicon->setAlignment(Qt::AlignCenter);favicon->setFixedSize(27,27);
        const QIcon icon=m_core->faviconForUrl(r.origin);
        favicon->setPixmap(icon.isNull()?Icons::pixmap(QStringLiteral("globe"),18,c.muted):icon.pixmap(QSize(22,22)));
        row->addWidget(favicon);
        auto* values=new QWidget(site);auto* stack=new QVBoxLayout(values);stack->setContentsMargins(0,0,0,0);stack->setSpacing(4);
        stack->addWidget(label(r.origin,values,QStringLiteral("promptOrigin")));
        if(!r.account.isEmpty())stack->addWidget(label(r.account,values,QStringLiteral("promptAccount")));
        if(r.passwordMask)stack->addWidget(label(QStringLiteral("••••••••••"),values,QStringLiteral("promptMask")));
        row->addWidget(values,1);m_layout->addWidget(site);
    }
    if(!r.detail.isEmpty())m_layout->addWidget(label(r.detail,this,QStringLiteral("promptHint")));
    if(!r.choices.isEmpty()){
        m_choices=new QListWidget(this);m_choices->setObjectName(QStringLiteral("promptChoices"));
        m_choices->setSelectionMode(QAbstractItemView::SingleSelection);
        m_choices->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        for(const auto& choice:r.choices)new QListWidgetItem(choice,m_choices);
        m_choices->setCurrentRow(0);
        m_choices->setFixedHeight(qBound(40,int(r.choices.size())*36+4,170));
        m_layout->addWidget(m_choices);
    }
    auto* actions=new QHBoxLayout;actions->addStretch(1);
    auto* cancel=new QPushButton(r.secondary.isEmpty()?trText("Отмена"):r.secondary,this);cancel->setObjectName(QStringLiteral("promptCancel"));
    auto* accept=new QPushButton(r.primary.isEmpty()?trText("Готово"):r.primary,this);accept->setObjectName(r.danger?QStringLiteral("promptDanger"):QStringLiteral("promptAccept"));
    accept->setProperty("embeddedPrimary",true);
    actions->addWidget(cancel);actions->addWidget(accept);m_layout->addLayout(actions);
    connect(cancel,&QPushButton::clicked,this,&BrowserPromptPanel::dismiss);
    connect(accept,&QPushButton::clicked,this,[this]{finish(true);});
    if(m_choices)connect(m_choices,&QListWidget::itemDoubleClicked,this,[this](QListWidgetItem*){finish(true);});
    refreshTheme();show();raise();
}
void BrowserPromptPanel::finish(bool accepted)
{
    const QString selected=m_choices&&m_choices->currentItem()?m_choices->currentItem()->text():QString();
    if(accepted && m_choices && !m_choices->currentItem())return;
    disconnect(m_scopeConnection);m_scopeConnection={};if(m_scope)m_scope->removeEventFilter(this);m_scope.clear();
    auto callback=std::exchange(m_callback,EmbeddedPromptCallback{});
    hide();
    clearContent();
    if(callback)callback(accepted,accepted?selected:QString());
}
void BrowserPromptPanel::dismiss(){finish(false);}
bool BrowserPromptPanel::eventFilter(QObject* object,QEvent* event)
{
    if(object==m_scope && event->type()==QEvent::Hide && isVisible())dismiss();
    return QFrame::eventFilter(object,event);
}

void BrowserPromptPanel::reposition(int top)
{
    if(!parentWidget()||!isVisible())return;
    const int width=qBound(260,parentWidget()->width()-28,385);
    setFixedWidth(width);adjustSize();
    int y=qBound(8,top,qMax(8,parentWidget()->height()-height()-10));
    move(qMax(8,parentWidget()->width()-width-15),y);raise();
}
void BrowserPromptPanel::refreshTheme()
{
    const auto& c=m_core->theme()->colors();
    const QString border=rgba(c.border);
    setStyleSheet(QStringLiteral(
        "QFrame#embeddedBrowserPrompt {background:%1;border:1px solid %2;border-radius:15px;}"
        "QFrame#promptDetails {background:%3;border:1px solid %2;border-radius:10px;}"
        "QLabel {background:transparent;color:%4;border:none;}"
        "QLabel#promptTitle {font-size:15px;font-weight:600;}"
        "QLabel#promptOrigin {font-size:13px;font-weight:600;}"
        "QLabel#promptAccount,QLabel#promptMask {font-size:13px;color:%4;}"
        "QLabel#promptHint {font-size:12px;color:%5;}"
        "QToolButton#promptClose {background:transparent;border:none;border-radius:8px;}"
        "QToolButton#promptClose:hover {background:rgba(255,255,255,18);}"
        "QPushButton {min-width:0;background:rgba(255,255,255,14);border:1px solid %2;border-radius:9px;padding:7px 13px;color:%4;}"
        "QPushButton:hover {background:rgba(255,255,255,27);}"
        "QPushButton#promptAccept {background:%6;border-color:%6;color:#fff;}"
        "QPushButton#promptAccept:hover {background:%7;border-color:%7;}"
        "QPushButton#promptDanger {background:rgba(166,90,90,38);border-color:%8;color:%4;}"
        "QListWidget#promptChoices {background:%3;border:1px solid %2;border-radius:9px;outline:none;color:%4;padding:3px;}"
        "QListWidget#promptChoices::item {padding:8px;border-radius:6px;}"
        "QListWidget#promptChoices::item:selected {background:%6;color:white;}"
    ).arg(c.bgBase.name(),border,c.bgDeep.name(),c.text.name(),c.muted.name(),c.accent.name(),c.accentHover.name(),c.danger.name()));
}
