(function () {
    'use strict';
    // No browser language detection here: edition and strings come from the OS-aware bridge.
    const en = {
        title:'Make DeepTiz your default browser', diagram:'Diagram, not a system window',
        defaultApps:'Default apps', webBrowser:'Web browser', chooseApp:'Choose DeepTiz Browser',
        setDefault:'Set default', protocolHint:'If there is no button, choose DeepTiz for HTTP and HTTPS separately.',
        openSettings:'Open Windows settings', back:'Back', next:'Next', close:'Close',
        success:'Ready: HTTP and HTTPS open in DeepTiz Browser.', continue:'Continue', searchApp:'Find DeepTiz Browser'
    };
    const glyphs = {
        cross:'<path d="M6 6l12 12M18 6L6 18"/>',
        globe:'<circle cx="12" cy="12" r="9"/><path d="M3 12h18M12 3a14 14 0 0 1 0 18M12 3a14 14 0 0 0 0 18"/>',
        arrow:'<path d="m9 6 6 6-6 6"/>',
        search:'<circle cx="10.5" cy="10.5" r="6.5"/><path d="m15.5 15.5 4 4"/>',
        check:'<path d="m5 12 4 4L19 6"/>'
    };
    function icon(name, cls) {
        return '<svg class="' + (cls || '') + '" aria-hidden="true" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.7" stroke-linecap="round" stroke-linejoin="round">' + glyphs[name] + '</svg>';
    }
    function make(tag, cls, txt) {
        const el = document.createElement(tag); if (cls) el.className = cls;
        if (typeof txt === 'string') el.textContent = txt; return el;
    }
    function btn(cls, txt, handler) {
        const b = make('button', 'dtwg-btn ' + cls, txt);
        b.type = 'button'; b.addEventListener('click', handler); return b;
    }
    let current = null;
    function open(info, callbacks) {
        if (current || !info || info.platform !== 'windows' || !['10','11'].includes(String(info.edition))) return false;
        if (typeof HTMLDialogElement === 'undefined' || typeof HTMLDialogElement.prototype.showModal !== 'function') return false;
        const s = {};
        Object.keys(en).forEach(function (k) {
            const v = info.strings && info.strings[k];
            s[k] = typeof v === 'string' && v.trim() ? v : en[k];
        });
        const is11 = String(info.edition) === '11';
        const dialog = make('dialog','dt-win-guide');
        dialog.setAttribute('translate','no');
        dialog.setAttribute('data-dt-noi18n','');
        const lang = String(info.systemLanguage || 'en').replace(/_/g,'-');
        dialog.setAttribute('lang',lang);
        dialog.setAttribute('dir',/^(ar|fa|he)(-|$)/i.test(lang) ? 'rtl' : 'ltr');
        dialog.setAttribute('aria-labelledby','dtwg-title');
        const shell = make('div','dtwg-shell');
        const head = make('header','dtwg-head');
        const intro = make('div');
        intro.append(make('div','dtwg-eyebrow','Windows '+ (is11 ? '11' : '10') + ' · ' + s.defaultApps));
        const title = make('h2','dtwg-title',s.title); title.id='dtwg-title';
        intro.append(title);
        const close = btn('dtwg-close','',function () { dismiss(false); });
        close.innerHTML = icon('cross');
        close.style.width='38px'; close.setAttribute('aria-label',s.close); close.title = s.close;
        head.append(intro,close); shell.append(head);
        const body = make('div','dtwg-body');
        const actions = make('footer','dtwg-actions');
        const nav = make('div','dtwg-nav');
        const back = btn('',s.back,function () { setStep(index-1); });
        const next = btn('',s.next,function () { setStep(index+1); });
        const primary = btn('dtwg-primary',s.openSettings,function () {
            if (completed) { dismiss(true); return; }
            if (busy) return;
            busy = true; primary.disabled = true; primary.setAttribute('aria-busy','true');
            try { callbacks.openSettings(); } catch (_) { setBusy(false); }
        });
        nav.append(back,next); actions.append(nav,primary); shell.append(body,actions); dialog.append(shell);
        const previousFocus = document.activeElement;
        let index = is11 && info.targeted ? 1 : 0;
        const count = is11 ? 3 : 2;
        let completed = false, busy = false;
        function dismiss(advance) {
            if (!current) return;
            current = null;
            dialog.close(); dialog.remove();
            if (advance) callbacks.continue();
            else callbacks.close();
            if (!advance && previousFocus && !previousFocus.disabled && previousFocus.isConnected) previousFocus.focus({preventScroll:true});
        }
        dialog.addEventListener('cancel',function (e) { e.preventDefault(); dismiss(false); });
        dialog.addEventListener('keydown',function (e) {
            // Esc closes only this guide, never the outer onboarding page.
            if (e.key === 'Escape') { e.preventDefault(); e.stopImmediatePropagation(); dismiss(false); }
        },true);
        function line(width) {
            const r = make('span','dtwg-line'); r.style.width=width+'%'; return r;
        }
        function row(txt, opts) {
            opts = opts || {};
            const el = make('div','dtwg-row' + (opts.active?' dtwg-highlight':'') + (opts.search?' dtwg-search':'') + (opts.button?' dtwg-ui-button':''));
            if (opts.logo) {
                const logo=make('img'); logo.src='/assets/logo-64.png'; logo.alt=''; el.append(logo);
            } else if (opts.icon) { el.insertAdjacentHTML('beforeend',icon(opts.icon)); }
            el.append(make('span','',txt));
            if (opts.arrow) el.insertAdjacentHTML('beforeend',icon('arrow','dtwg-arrow'));
            return el;
        }
        function dim() { const r = make('div','dtwg-row dtwg-dim-row'); r.append(line(48)); return r; }
        function protocol(name) {
            const r=make('div','dtwg-row');
            r.append(make('span','',name));
            r.append(row('DeepTiz Browser',{logo:true,active:true,arrow:true}));
            return r;
        }
        function diagram() {
            const fig = make('div','dtwg-diagram');
            // Schematic is illustrative, never interactive; action buttons live outside.
            fig.setAttribute('role','img');
            fig.setAttribute('aria-label',s.diagram + ' · ' + s.defaultApps + ' · ' + heading());
            const bar = make('div','dtwg-diagram-head');
            bar.append(make('span','',s.defaultApps),make('span','dtwg-diagram-tag',s.diagram));
            const screen=make('div','dtwg-screen');
            const side=make('div','dtwg-sidebar');
            side.append(line(74),line(51),make('div','dtwg-side-current',s.defaultApps),line(66),line(48),line(78));
            const panel=make('div','dtwg-screen-content');
            if (!is11) {
                panel.append(make('div','dtwg-panel-heading',s.defaultApps));
                if (index===0) {
                    panel.append(dim(),dim(),make('div','dtwg-ui-label',s.webBrowser),row(s.webBrowser,{icon:'globe',arrow:true,active:true}),dim());
                } else {
                    panel.append(make('div','dtwg-ui-label',s.webBrowser),row(s.webBrowser,{icon:'globe',arrow:true}),make('div','dtwg-ui-label',s.chooseApp),dim(),row('DeepTiz Browser',{logo:true,active:true}));
                }
            } else if(index===0) {
                panel.append(make('div','dtwg-panel-heading',s.defaultApps),row('DeepTiz Browser',{icon:'search',search:true,active:true}),row('DeepTiz Browser',{logo:true,arrow:true,active:true}),dim());
            } else {
                panel.append(make('div','dtwg-panel-heading','DeepTiz Browser'),row(s.setDefault,{button:true,active:index===1}));
                if(index===2) panel.append(protocol('HTTP'),protocol('HTTPS'));
                else panel.append(dim(),dim());
            }
            screen.append(side,panel); fig.append(bar,screen); return fig;
        }
        function heading() {
            if (!is11) return index===0 ? s.webBrowser : s.chooseApp;
            return index===0 ? s.searchApp : index===1 ? s.setDefault : 'HTTP · HTTPS';
        }
        function hint() {
            if (!is11) return index===0 ? s.defaultApps + ' → ' + s.webBrowser : s.webBrowser + ' → ' + s.chooseApp;
            return index===0 ? s.defaultApps + ' → ' + s.chooseApp : index===1 ? 'DeepTiz Browser → ' + s.setDefault : s.protocolHint;
        }
        function setStep(n) {
            if (completed) return;
            index = Math.max(0,Math.min(count-1,n));
            const copy=make('div','dtwg-copy');
            copy.setAttribute('aria-live','polite');
            copy.append(make('div','dtwg-count',String(index+1).padStart(2,'0') + ' / ' + String(count).padStart(2,'0')));
            copy.append(make('h3','dtwg-step-title',heading()),make('p','dtwg-help',hint()));
            const pager=make('div','dtwg-pager'); pager.setAttribute('aria-hidden','true');
            for(let i=0;i<count;++i) pager.append(make('span',i===index?'current':''));
            copy.append(pager); body.replaceChildren(copy,diagram());
            back.disabled=index===0; next.disabled=index===count-1;
        }
        function setBusy(b) {
            busy=!!b; primary.disabled=busy;
            if (busy) primary.setAttribute('aria-busy','true');
            else primary.removeAttribute('aria-busy');
        }
        function success() {
            if (completed) return;
            completed=true;
            const ok=make('div','dtwg-success');
            const badge=make('div','dtwg-check'); badge.innerHTML=icon('check');
            ok.setAttribute('role','status');
            ok.append(badge,make('h3','',s.success)); body.replaceChildren(ok);
            body.style.gridTemplateColumns='1fr';
            nav.hidden=true; actions.style.justifyContent='flex-end';
            primary.textContent=s.continue; setBusy(false); primary.focus({preventScroll:true});
        }
        setStep(index);
        document.body.append(dialog);
        current={ dialog:dialog, success:success, setBusy:setBusy };
        try { dialog.showModal(); close.focus({preventScroll:true}); }
        catch (_) { current=null; dialog.remove(); return false; }
        return true;
    }
    window.DTWindowsDefaultGuide = {
        open:open,
        isOpen:function () { return !!current; },
        success:function () { if(current)current.success(); },
        setBusy:function (b) { if(current)current.setBusy(b); }
    };
})();
