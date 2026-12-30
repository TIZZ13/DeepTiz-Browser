// Password manager logic runs only in its own Qt isolated world, top HTTPS document.
// Do not collect keystrokes or transmit credentials except on explicit login/registration.
(function () {
    'use strict';
    if (window.top !== window || location.protocol !== 'https:' ||
        !window.qt || !qt.webChannelTransport || window.__dtPasswordFill) return;
    const origin = location.origin;
    const nonce = (crypto.randomUUID ? crypto.randomUUID() :
        Array.from(crypto.getRandomValues(new Uint32Array(4))).join('-'));
    let api = null, armed = false;
    const edited = new WeakSet();
    let pending = null, timer = null, serial = 0, lastFocus = null, lastAuto = null, lastSubmit = null;
    const visible = el => {
        if (!el || el.disabled || el.readOnly || el.type === 'hidden' || !el.isConnected) return false;
        const r = el.getBoundingClientRect(), s = getComputedStyle(el);
        return r.width > 0 && r.height > 0 && s.visibility !== 'hidden' && s.display !== 'none' && s.opacity !== '0';
    };
    const tokens = el => (el.getAttribute('autocomplete') || '').toLowerCase().split(/\s+/);
    const ident = el => ((el.name || '') + ' ' + (el.id || '') + ' ' + (el.getAttribute('aria-label') || '') + ' ' + (el.placeholder || '')).toLowerCase();
    const search = el => el.type === 'search' || el.closest('[role="search"]') ||
        /(?:^|[^a-z])(search|query|keyword|otp|captcha|verification|pin|cvc|cvv)(?:[^a-z]|$)/i.test(ident(el)) ||
        tokens(el).some(t => t === 'one-time-code' || t.startsWith('cc-'));
    const userCandidate = el => visible(el) && !search(el) && ['text','email','tel'].includes(el.type);
    const passCandidate = el => visible(el) && el.type === 'password' && !search(el);
    function scope(el) {
        if (!el) return null;
        return el.form || el.closest('form,[role="form"]');
    }
    function action(root, submit) {
        try {
            const form = root instanceof HTMLFormElement ? root : null;
            if (form && form.getAttribute('method') && form.method.toLowerCase() === 'get') return '';
            if (submit && submit.hasAttribute('formmethod') && submit.formMethod.toLowerCase() === 'get') return '';
            // A submit button can override the form's target. Before autofill
            // reject ambiguous forms whose submitters can send to other origins.
            if (form && !submit) {
                for (const button of form.elements) {
                    if (button.hasAttribute('formaction') && new URL(button.formAction,location.href).origin !== origin) return '';
                    if (button.hasAttribute('formmethod') && button.formMethod.toLowerCase() === 'get') return '';
                }
            }
            const target = submit && submit.hasAttribute('formaction') ? submit.formAction :
                (form && form.hasAttribute('action') ? form.action : location.href);
            return new URL(target,location.href).origin === origin ? origin : '';
        } catch (_) { return ''; }
    }
    function fields(root, preferred, submit) {
        if (!root || root.closest('[role="search"]') || !action(root,submit)) return null;
        const inputs = root instanceof HTMLFormElement ? Array.from(root.elements).filter(e=>e instanceof HTMLInputElement) :
            Array.from(root.querySelectorAll('input'));
        const passwords = inputs.filter(passCandidate);
        const possible = inputs.filter(userCandidate);
        let user = possible.find(e=>tokens(e).includes('username')) ||
            possible.find(e=>e.type === 'email' || /(?:user|login|email|identifier|account|phone|логин|почт)/i.test(ident(e))) || null;
        if (!user && passwords.length && root instanceof HTMLFormElement) {
            // Only a single unambiguous text-like field before a password.
            const preceding = possible.filter(e=>inputs.indexOf(e)<inputs.indexOf(passwords[0]));
            if (preceding.length === 1) user=preceding[0];
        }
        if (!passwords.length) return user && tokens(user).includes('username') ? {root,user,pass:null,registration:false} : null;
        const explicitNew = passwords.filter(p=>tokens(p).includes('new-password'));
        const current = passwords.find(p=>tokens(p).includes('current-password'));
        // Password changes or ambiguous multi-password forms must not be autofilled.
        let pass = explicitNew[0] || current || (passwords.includes(preferred)?preferred:passwords[0]);
        const registration = explicitNew.length > 0 || passwords.length > 1 ||
            /(?:signup|register|registration|create.account|new.password|confirm.password|регистрац)/i.test(ident(pass)+(root.id||''));
        return {root,user,pass,registration,passwords};
    }
    function candidateRoot(el) {
        const direct=scope(el); if(direct) return direct;
        // Form-less SPA: locate a small container holding a real password field.
        let node=el && el.parentElement, fallback=null;
        for(let i=0; node && i<6 && node!==document.body; i++,node=node.parentElement) {
            if(node.querySelectorAll('input[type="password"]').length === 1 &&
               node.querySelectorAll('input').length<=5) {
                if(!fallback)fallback=node;
                if(Array.from(node.querySelectorAll('input')).some(userCandidate)) return node;
            }
        }
        return fallback;
    }
    function request(f, focused) {
        if(!armed || !f || f.registration || (f.pass && (f.pass.value || edited.has(f.pass))))return;
        if(f.user && edited.has(f.user) && !f.user.value)return;
        if(!f.pass && (!f.user || f.user.value || edited.has(f.user)))return;
        const same = last => last && last.root===f.root && last.user===f.user && last.pass===f.pass;
        if(focused) { if(same(lastFocus))return;lastFocus=f; }
        else { if(same(lastAuto))return;lastAuto=f; }
        const token=nonce+':'+(++serial);
        pending={token,root:f.root,user:f.user,pass:f.pass,userOnly:!f.pass};
        api.requestFill(origin,origin,token,f.user?f.user.value:'',!f.pass,focused);
    }
    function scan() {
        timer=null;
        if(!armed || document.hidden)return;
        for(const p of document.querySelectorAll('input[type="password"],input[autocomplete~="username"]')){
            if(!visible(p))continue;
            const f=fields(candidateRoot(p),p,null);
            if(f && !f.registration){request(f,false);break;}
        }
    }
    function queueScan(){if(!timer)timer=setTimeout(scan,150);}
    function setValue(el,value) {
        if(!el || !visible(el) || edited.has(el) || el.value)return;
        const setter=Object.getOwnPropertyDescriptor(HTMLInputElement.prototype,'value').set;
        setter.call(el,value);
        el.dispatchEvent(new Event('input',{bubbles:true}));
        el.dispatchEvent(new Event('change',{bubbles:true}));
    }
    window.__dtPasswordFill = function(token,from,user,password,userOnly) {
        if(!armed || location.origin!==origin || from!==origin || !pending || pending.token!==token || pending.userOnly!==userOnly)return;
        const p=pending;pending=null;
        const f=fields(p.root,p.pass,null);
        if(!f || f.registration || f.user!==p.user || f.pass!==p.pass || !action(p.root,null))return;
        if(f.user && f.user.value && f.user.value!==user)return;
        setValue(f.user,user);
        if(!userOnly && f.pass && !f.pass.value && (!f.user || f.user.value===user) && action(p.root,null))
            setValue(f.pass,password);
    };
    function capture(root,submit,preferred) {
        if(!armed || !window.qt || !qt.webChannelTransport || !root || !action(root,submit))return;
        const f=fields(root,preferred,submit);if(!f)return;
        const user=f.user?f.user.value:'';
        if(!f.pass) {
            if(f.user && user && user.length<=512)
                api.stageUsername(origin,origin,user);
            return;
        }
        if(!edited.has(f.pass) || !f.pass.value || f.pass.value.length>4096 || user.length>512)return;
        // Registration confirmation must match; never confuse an old password
        // or a reset-code field with the new password.
        if(f.registration && f.passwords.length>1) {
            const others=f.passwords.filter(p=>p!==f.pass && !tokens(p).includes('current-password'));
            if(others.some(p=>p.value!==f.pass.value))return;
        }
        const now=Date.now();
        if(lastSubmit && lastSubmit.root===root && now-lastSubmit.at<1200)return;
        lastSubmit={root,at:now};
        api.submitLogin(origin,origin,user,f.pass.value);
    }
    function start() {
        armed=true;
        document.addEventListener('input',e=>{if(e.isTrusted && e.target instanceof HTMLInputElement){edited.add(e.target);}},true);
        document.addEventListener('focusin',e=>{if(e.isTrusted && e.target instanceof HTMLInputElement && (passCandidate(e.target)||userCandidate(e.target))){
            const f=fields(candidateRoot(e.target),e.target,null);if(f)request(f,true);
        }},true);
        document.addEventListener('submit',e=>{if(e.isTrusted && e.target instanceof HTMLFormElement)capture(e.target,e.submitter,null);},true);
        document.addEventListener('click',e=>{
            if(!e.isTrusted)return;
            const btn=e.target.closest('button,input[type="submit"],[role="button"]');if(!btn || btn.disabled)return;
            const root=candidateRoot(btn);if(!root)return;
            // Real submit events cover normal forms. Support explicitly labelled
            // login/registration/next buttons on SPA pages without guessing searches.
            const text=(btn.textContent||btn.value||btn.getAttribute('aria-label')||'').trim();
            const submit=btn.type==='submit' && (btn.form || btn.closest('form'));
            if(submit || /^(?:sign[ -]?in|log[ -]?in|sign[ -]?up|register|create account|continue|next|войти|вход|зарегистрироваться|создать аккаунт|продолжить|далее)$/i.test(text))
                capture(root,btn,null);
        },true);
        document.addEventListener('visibilitychange',()=>{if(!document.hidden)queueScan();});
        const selector='input[type="password"],input[autocomplete~="username"]';
        const relevant=node=>node instanceof Element && (node.matches(selector) || !!node.querySelector(selector));
        new MutationObserver(records=>{
            for(const r of records) {
                if(r.type==='attributes' && relevant(r.target)){queueScan();return;}
                for(const added of r.addedNodes)if(relevant(added)){queueScan();return;}
            }
        }).observe(document.documentElement,{childList:true,subtree:true,attributes:true,attributeFilter:['type','hidden','style','class','autocomplete','action','formaction','method','formmethod']});
        queueScan();
    }
    try { new QWebChannel(qt.webChannelTransport,ch=>{api=ch.objects.passwords;if(api)api.ready(origin,ok=>{if(ok)start();});}); } catch (_) {}
})();
