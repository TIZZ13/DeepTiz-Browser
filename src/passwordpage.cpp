#include "passwordpage.h"
#include "passwordvault.h"
#include "browsertab.h"
#include "browserwindow.h"
#include "browserprompt.h"
#include "i18n.h"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QWebChannel>
#include <QWebEnginePage>
#include <QWebEngineScript>
#include <QWebEngineScriptCollection>

namespace dt {
PasswordPage::PasswordPage(BrowserTab* tab, QWebEnginePage* page, PasswordVault* vault)
    : QObject(page), m_tab(tab), m_page(page), m_vault(vault), m_channel(new QWebChannel(this))
{
    m_channel->registerObject(QStringLiteral("passwords"), this);
    QFile transport(QStringLiteral(":/scripts/qwebchannel.js"));
    QFile logic(QStringLiteral(":/scripts/passwordforms.js"));
    if (!transport.open(QIODevice::ReadOnly) || !logic.open(QIODevice::ReadOnly)) return;
    QWebEngineScript script;
    script.setName(QStringLiteral("deeptiz-password-forms"));
    script.setWorldId(World);
    script.setInjectionPoint(QWebEngineScript::DocumentReady);
    script.setRunsOnSubFrames(false);
    script.setSourceCode(QString::fromUtf8(transport.readAll())+QLatin1Char('\n')+QString::fromUtf8(logic.readAll()));
    page->scripts().insert(script);
}
void PasswordPage::detach()
{
    m_target.clear();
    m_stagedUser.clear(); m_stagedOrigin.clear();
    if (m_page && m_page->webChannel() == m_channel) m_page->setWebChannel(nullptr);
}
void PasswordPage::configure(const QUrl& target)
{
    const QString origin = passwordOrigin(target);
    if (!m_page || !m_tab || m_tab->isPrivate() || !m_vault || !m_vault->enabled() || origin.isEmpty()) { detach(); return; }
    if (!m_stagedOrigin.isEmpty() && m_stagedOrigin != origin) { m_stagedUser.clear(); m_stagedOrigin.clear(); }
    m_target = origin;
    if (m_page->webChannel() != m_channel) m_page->setWebChannel(m_channel,World);
}
bool PasswordPage::ready(const QString& origin) const { return trusted(origin,origin); }
bool PasswordPage::trusted(const QString& origin,const QString& action) const
{
    return m_page && m_tab && !m_tab->isPrivate() && m_vault && m_vault->enabled()
        && !origin.isEmpty() && origin==action && origin==m_target
        && origin==passwordOrigin(m_page->url()) && m_page->webChannel()==m_channel;
}
bool PasswordPage::active() const
{
    auto* w = m_tab ? m_tab->browserWindow() : nullptr;
    return w && w->isVisible() && !w->isMinimized() && w->isTabVisibleInSplit(m_tab);
}
void PasswordPage::stageUsername(const QString& origin,const QString& action,const QString& user)
{
    if (!trusted(origin,action) || !active() || user.trimmed().isEmpty() || user.size()>512) return;
    m_stagedOrigin=origin;m_stagedUser=user;m_stagedClock.restart();
}
void PasswordPage::submitLogin(const QString& origin,const QString& action,const QString& user,const QString& password)
{
    if (!trusted(origin,action) || !active()) return;
    QString account=user;
    if (account.isEmpty() && m_stagedOrigin==origin && m_stagedClock.isValid() && m_stagedClock.elapsed()<120000)
        account=m_stagedUser;
    SavedLogin login{origin,account,password};
    if (!validLogin(login)) return;
    if (m_lastOrigin==origin && m_lastUser==account && m_offerClock.isValid() && m_offerClock.elapsed()<1500) return;
    m_lastOrigin=origin;m_lastUser=account;m_offerClock.restart();
    m_stagedUser.clear();m_stagedOrigin.clear();
    m_tab->browserWindow()->offerPasswordSave(login,m_tab);
}
void PasswordPage::requestFill(const QString& origin,const QString& action,const QString& token,
                               const QString& typedUser,bool userOnly,bool focused)
{
    if (!trusted(origin,action) || !active() || !m_vault->autofill() || !m_vault->hasStoredVault() ||
        token.isEmpty() || token.size()>128 || typedUser.size()>512) return;
    const QPointer<PasswordPage> self(this);
    m_vault->load([self,origin,action,token,typedUser,userOnly,focused](bool ok) {
        if (!self || !ok || !self->trusted(origin,action) || !self->active() || !self->m_vault->autofill()) return;
        auto entries = self->m_vault->forOrigin(origin);
        QString user = typedUser;
        if(user.isEmpty() && self->m_stagedOrigin==origin && self->m_stagedClock.isValid() && self->m_stagedClock.elapsed()<120000)
            user=self->m_stagedUser;
        if(!user.isEmpty()) entries.removeIf([&](const SavedLogin& l){return l.user!=user;});
        if(entries.isEmpty()) return;
        if(entries.size()==1) {
            self->fillLogin(origin,action,token,entries.first(),userOnly);
            return;
        }
        if(!focused||!self->active()||self->m_choosing)return;
        EmbeddedPrompt prompt;
        prompt.title=I18n::t(QStringLiteral("Выберите аккаунт"));
        prompt.origin=origin;
        prompt.primary=I18n::t(QStringLiteral("Заполнить"));
        prompt.secondary=I18n::t(QStringLiteral("Отмена"));
        for(const auto& entry:entries)prompt.choices.append(entry.user);
        self->m_choosing=true;
        self->m_tab->browserWindow()->showEmbeddedPrompt(prompt,self->m_tab,[self,origin,action,token,userOnly](bool selected,const QString& user){
            if(!self)return;
            self->m_choosing=false;
            if(!selected||!self->trusted(origin,action)||!self->active()||!self->m_vault->autofill())return;
            // Read the selected entry again: a user may have deleted/updated
            // an account while the choice was displayed.
            for(const auto& entry:self->m_vault->forOrigin(origin))
                if(entry.user==user){self->fillLogin(origin,action,token,entry,userOnly);break;}
        });
    });
}
void PasswordPage::fillLogin(const QString& origin,const QString& action,const QString& token,const SavedLogin& login,bool userOnly)
{
    if(!validLogin(login)||!trusted(origin,action)||!active()||!m_vault->autofill())return;
    // The isolated document checks nonce, origin and form action before filling.
    QJsonArray args{token,origin,login.user,userOnly?QString():login.password,userOnly};
    const QString js=QStringLiteral("window.__dtPasswordFill && window.__dtPasswordFill.apply(null,")+
        QString::fromUtf8(QJsonDocument(args).toJson(QJsonDocument::Compact))+QStringLiteral(")");
    m_page->runJavaScript(js,World);
}

}
