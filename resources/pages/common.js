/* DeepTiz Browser — shared helpers for internal pages */
(function () {
    'use strict';
    if (window.top !== window.self) {
        document.documentElement.innerHTML = '';
        return;
    }

    var THEME_KEYS = [
        'bgDeep', 'bgBase', 'surface', 'surfaceSolid', 'surfaceAlt', 'text', 'muted', 'faint',
        'border', 'borderStrong', 'accent', 'accentHover', 'accentSoft', 'accentText',
        'danger', 'dangerSoft', 'success', 'successSoft'
    ];

    var lastThemeKey = '';
    function applyTheme(t) {
        if (!t) return;
        var key = JSON.stringify(t);
        if (key === lastThemeKey) return;
        lastThemeKey = key;
        var root = document.documentElement;
        THEME_KEYS.forEach(function (k) {
            if (t[k] !== undefined) root.style.setProperty('--' + k, t[k]);
        });
        var fid = t.font || 'inter';
        var stack = fid === 'inter'
            ? "'Inter', 'Noto Sans', system-ui, -apple-system, sans-serif"
            : "'DT-" + fid + "', 'Inter', 'Noto Sans', system-ui, -apple-system, sans-serif";
        root.style.setProperty('--font', stack);
        root.setAttribute('data-font', fid);
        root.classList.toggle('no-anim', t.animations === false);
    }

    function bootState() {
        var b = window.__DT_BOOT_STATE;
        if (b && typeof b === 'object') return b;
        return null;
    }
    var initialBoot = bootState();
    if (initialBoot && initialBoot.ui && initialBoot.ui.theme) {
        try { applyTheme(initialBoot.ui.theme); } catch (e) {}
    }

    var toastTimer = null;
    function toast(msg, ms) {
        var el = document.getElementById('dt-toast');
        if (!el) {
            el = document.createElement('div');
            el.id = 'dt-toast';
            el.className = 'toast';
            el.setAttribute('role', 'status');
            document.body.appendChild(el);
        }
        el.textContent = msg;
        el.classList.add('show');
        clearTimeout(toastTimer);
        toastTimer = setTimeout(function () { el.classList.remove('show'); }, ms || 2300);
    }

    function connect(cb) {
        var tries = 0;
        (function attempt() {
            if (window.qt && qt.webChannelTransport && window.QWebChannel) {
                new QWebChannel(qt.webChannelTransport, function (ch) {
                    window.deep = ch.objects.deep;
                    if (cb) cb(window.deep);
                });
                return;
            }
            if (++tries > 400) {
                console.error('DeepTiz: QWebChannel transport is unavailable');
                if (cb) cb(null);
                return;
            }
            setTimeout(attempt, 25);
        })();
    }

    function esc(s) {
        return String(s == null ? '' : s).replace(/[&<>"']/g, function (c) {
            return { '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c];
        });
    }

    var LOCALES = {
        en: 'en-US', ru: 'ru-RU', kk: 'kk-KZ', be: 'be-BY', pt: 'pt-PT', de: 'de-DE',
        uk: 'uk-UA', es: 'es-ES', fr: 'fr-FR', it: 'it-IT', pl: 'pl-PL', tr: 'tr-TR',
        zh: 'zh-CN', ja: 'ja-JP', ko: 'ko-KR', ar: 'ar-SA', hi: 'hi-IN', id: 'id-ID',
        nl: 'nl-NL', sv: 'sv-SE', cs: 'cs-CZ', ro: 'ro-RO', et: 'et-EE', lv: 'lv-LV',
        lt: 'lt-LT', vi: 'vi-VN', fa: 'fa-IR', he: 'he-IL'
    };
    var I18N = (typeof window !== 'undefined' && window.__DT_I18N) ? window.__DT_I18N : null;
    var dtLang = (typeof window !== 'undefined' && window.__DT_LANG) ? window.__DT_LANG
               : ((I18N && I18N.default) || 'en');
    var curDict = null;
    var langLoads = {};
    var applySeq = 0;

    function langExists(code) {
        if (!code) return false;
        if (I18N && I18N.languages) {
            for (var i = 0; i < I18N.languages.length; i++) {
                if (I18N.languages[i] && I18N.languages[i].code === code) return true;
            }
        }
        return code === 'ru' || code === 'en';
    }
    function dictFor(lang) {
        if (!lang || lang === 'ru') return null;
        var loaded = window.__DT_I18N_LANG;
        if (loaded && loaded[lang]) return loaded[lang];
        if (I18N && I18N.dict && I18N.dict[lang]) return I18N.dict[lang];
        return null;
    }
    function loadLangDict(lang, cb) {
        if (lang === 'ru' || dictFor(lang)) { cb(true); return; }
        if (langLoads[lang]) { langLoads[lang].push(cb); return; }
        langLoads[lang] = [cb];
        var s = document.createElement('script');
        s.src = '/assets/i18n/' + encodeURIComponent(lang) + '.js';
        s.async = true;
        var finish = function (ok) {
            var cbs = langLoads[lang] || [];
            delete langLoads[lang];
            for (var i = 0; i < cbs.length; i++) {
                try { cbs[i](ok); } catch (e) {}
            }
        };
        s.onload = function () { finish(!!dictFor(lang)); };
        s.onerror = function () { finish(false); };
        (document.head || document.documentElement || document).appendChild(s);
    }
    function normKey(t) {
        return String(t == null ? '' : t).replace(/\s+/g, ' ').trim();
    }
    function dictLookup(dict, raw) {
        if (!dict || raw == null) return null;
        var str = String(raw);
        if (Object.prototype.hasOwnProperty.call(dict, str) && dict[str]) return dict[str];
        var n = normKey(str);
        if (!n) return null;
        if (Object.prototype.hasOwnProperty.call(dict, n) && dict[n]) return dict[n];
        return null;
    }
    function tr(raw) {
        if (dtLang === 'ru') return raw;
        var d = curDict || (curDict = dictFor(dtLang));
        var v = dictLookup(d, raw);
        return (v == null) ? raw : v;
    }
    function locale() { return LOCALES[dtLang] || 'en-US'; }

    function fmtNum(n) {
        try { return Number(n || 0).toLocaleString(locale()); }
        catch (e) { return String(Number(n || 0)); }
    }

    function fmtBytes(n) {
        n = Number(n || 0);
        var units = [tr('Б'), tr('КБ'), tr('МБ'), tr('ГБ'), tr('ТБ')];
        if (n < 1024) return Math.round(n) + ' ' + units[0];
        var i = 0;
        do { n /= 1024; i++; } while (n >= 1024 && i < units.length - 1);
        var num;
        try { num = n.toLocaleString(locale(), { maximumFractionDigits: 1 }); }
        catch (e) { num = n.toFixed(1); }
        return num + ' ' + units[i];
    }

    function fmtTime(ms) {
        try {
            var d = new Date(Number(ms));
            var now = new Date();
            var time = d.toLocaleTimeString(locale(), { hour: '2-digit', minute: '2-digit' });
            if (d.toDateString() === now.toDateString()) return tr('Сегодня') + ', ' + time;
            var y = new Date(now.getTime());
            y.setDate(now.getDate() - 1);
            if (d.toDateString() === y.toDateString()) return tr('Вчера') + ', ' + time;
            var date = d.toLocaleDateString(locale(), { day: 'numeric', month: 'short' });
            var years = d.getFullYear() !== now.getFullYear() ? ' ' + d.getFullYear() : '';
            return date + years + ', ' + time;
        } catch (e) { return ''; }
    }

    function hostOf(url) {
        try { return new URL(url).hostname.replace(/^www\./, ''); }
        catch (e) { return String(url || ''); }
    }

    function siteLetter(url) {
        var h = hostOf(url);
        var ch = h.replace(/^[^a-zа-я0-9]+/i, '').charAt(0);
        return (ch || '?').toUpperCase();
    }

    var PATHS = {
        external: '<path d="M15 3h6v6"/><path d="M10 14 21 3"/><path d="M18 13v6a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2V8a2 2 0 0 1 2-2h6"/>',
        trash: '<path d="M3 6h18"/><path d="M8 6V4a1 1 0 0 1 1-1h6a1 1 0 0 1 1 1v2"/><path d="M19 6l-1 14a2 2 0 0 1-2 2H8a2 2 0 0 1-2-2L5 6"/><path d="M10 11v6M14 11v6"/>',
        globe: '<circle cx="12" cy="12" r="9"/><path d="M3 12h18"/><path d="M12 3a14 14 0 0 1 0 18a14 14 0 0 1 0-18"/>',
        copy: '<rect x="9" y="9" width="12" height="12" rx="2"/><path d="M5 15H4a2 2 0 0 1-2-2V4a2 2 0 0 1 2-2h9a2 2 0 0 1 2 2v1"/>',
        download: '<path d="M12 3v12"/><path d="m7 10 5 5 5-5"/><path d="M4 21h16"/>',
        pause: '<rect x="6" y="4" width="4" height="16" rx="1"/><rect x="14" y="4" width="4" height="16" rx="1"/>',
        play: '<path d="m7 4 13 8-13 8z"/>',
        x: '<path d="M18 6 6 18M6 6l12 12"/>',
        refresh: '<path d="M21 12a9 9 0 1 1-2.64-6.36"/><path d="M21 3v6h-6"/>',
        search: '<circle cx="11" cy="11" r="7"/><path d="m21 21-4-4"/>',
        history: '<path d="M3 12a9 9 0 1 0 3-6.7L3 8"/><path d="M3 3v5h5"/><path d="M12 7v5l3 2"/>',
        bookmark: '<path d="M6 3h12a1 1 0 0 1 1 1v17l-7-4-7 4V4a1 1 0 0 1 1-1z"/>',
        star: '<path d="m12 3 2.7 5.6 6.1.9-4.4 4.3 1 6.1L12 17l-5.4 2.9 1-6.1L3.2 9.5l6.1-.9z"/>',
        shield: '<path d="M12 3 4 6v6c0 5 3.4 8.2 8 9 4.6-.8 8-4 8-9V6z"/>',
        'shield-check': '<path d="M12 3 4 6v6c0 5 3.4 8.2 8 9 4.6-.8 8-4 8-9V6z"/><path d="m9 12 2 2 4-4"/>',
        folder: '<path d="M3 7a2 2 0 0 1 2-2h4l2 2h8a2 2 0 0 1 2 2v9a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z"/>',
        alert: '<path d="M12 3 2 20h20z"/><path d="M12 9v5M12 17h.01"/>',
        check: '<path d="m5 12 4.5 4.5L19 7"/>',
        info: '<circle cx="12" cy="12" r="9"/><path d="M12 11v6M12 7h.01"/>',
        plus: '<path d="M12 5v14M5 12h14"/>',
        'arrow-left': '<path d="m15 18-6-6 6-6"/>',
        clock: '<circle cx="12" cy="12" r="9"/><path d="M12 7v5l3 2"/>',
        lock: '<rect x="5" y="11" width="14" height="10" rx="2"/><path d="M8 11V8a4 4 0 0 1 8 0v3"/>'
    };

    function icon(name, size) {
        var body = PATHS[name] || '';
        var s = size || 16;
        return '<svg width="' + s + '" height="' + s + '" viewBox="0 0 24 24" fill="none" stroke="currentColor" ' +
            'stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">' + body + '</svg>';
    }

    /* ------------------------------- i18n ---------------------------------- */
    var SKIP_SELECTOR = 'script,style,noscript,svg,textarea,code,pre,[translate="no"],[data-dt-noi18n],.dl-name,.dl-url,.dl-meta,.dl-scan,.dl-state,.hist-title,.hist-url,.bm-title,.bm-url,.note-text,.search-mirror';
    var ATTRS = ['placeholder', 'title', 'aria-label', 'alt'];
    var observing = false;
    var observer = null;

    function shouldSkip(el) {
        if (!el || el.nodeType !== 1) return false;
        try { return !!el.closest(SKIP_SELECTOR); } catch (e) { return false; }
    }
    function translateTextNode(node) {
        var parent = node.parentNode;
        if (!parent || shouldSkip(parent)) return;
        if (parent.nodeName === 'TITLE') {
            // title — одна строка, переводим целиком
        }
        var cur = node.nodeValue;
        if (cur === node.__dtApplied && node.__dtLang === dtLang) return;
        var orig = node.__dtOrig;
        if (orig === undefined || (node.__dtLang === dtLang && node.__dtApplied !== undefined && cur !== node.__dtApplied && cur !== node.__dtOrig)) {
            orig = cur;
            node.__dtOrig = orig;
        } else if (node.__dtLang === dtLang && node.__dtApplied !== undefined && cur !== node.__dtApplied && cur !== node.__dtOrig && cur !== node.__dtRendered) {
            orig = cur;
            node.__dtOrig = orig;
        }
        var m = /^(\s*)([\s\S]*?)(\s*)$/.exec(orig);
        if (!m) return;
        var body = m[2];
        if (!body || !/[\u0400-\u04FF]/.test(body)) {
            node.__dtRendered = orig;
            node.__dtApplied = orig;
            node.__dtLang = dtLang;
            return;
        }
        var d = dictFor(dtLang);
        var out = (dtLang === 'ru') ? body : dictLookup(d, body);
        if (out == null && dtLang !== 'ru' && /^—\s+/.test(body)) {
            var rest = body.replace(/^—\s+/, '');
            var trRest = dictLookup(d, rest);
            if (trRest != null) out = '— ' + trRest;
        }
        if (out == null) out = body;
        var rendered = m[1] + out + m[3];
        node.__dtRendered = rendered;
        node.__dtLang = dtLang;
        if (cur !== rendered) node.nodeValue = rendered;
        node.__dtApplied = node.nodeValue;
    }
    function translateAttrs(el) {
        if (!el || el.nodeType !== 1 || shouldSkip(el)) return;
        for (var i = 0; i < ATTRS.length; i++) {
            var a = ATTRS[i];
            if (!el.hasAttribute(a)) continue;
            var key = 'data-dt-orig-' + a;
            var cur = el.getAttribute(a) || '';
            var orig = el.hasAttribute(key) ? el.getAttribute(key) : null;
            var applied = el.getAttribute('data-dt-applied-' + a);
            var lkey = 'data-dt-lang-' + a;
            var prevLang = el.getAttribute(lkey);
            if (orig === null || (prevLang === dtLang && applied !== null && cur !== applied && cur !== orig)) {
                orig = cur;
                el.setAttribute(key, orig);
            }
            var d = dictFor(dtLang);
            var out = (dtLang === 'ru') ? orig : (dictLookup(d, orig) || dictLookup(d, normKey(orig)));
            if (out == null && dtLang !== 'ru' && orig.indexOf(' · ') >= 0) {
                var parts = orig.split(' · ');
                var changedPart = false;
                for (var pi = 0; pi < parts.length; pi++) {
                    var pv = dictLookup(d, parts[pi]);
                    if (pv != null && pv !== parts[pi]) { parts[pi] = pv; changedPart = true; }
                }
                if (changedPart) out = parts.join(' · ');
            }
            if (out == null && dtLang !== 'ru' && orig.indexOf('\n') >= 0) {
                var lines = orig.split('\n');
                var changedLine = false;
                for (var li = 0; li < lines.length; li++) {
                    var lv = dictLookup(d, lines[li]);
                    if (lv != null && lv !== lines[li]) { lines[li] = lv; changedLine = true; }
                }
                if (changedLine) out = lines.join('\n');
            }
            if (out == null) out = orig;
            if (cur !== out || applied === null || prevLang !== dtLang) {
                try { el.setAttribute(a, out); } catch (e) {}
                el.setAttribute('data-dt-applied-' + a, out);
                el.setAttribute(lkey, dtLang);
            }
        }
    }
    function walk(root) {
        if (!root) return;
        if (root.nodeType === 3) { translateTextNode(root); return; }
        if (root.nodeType !== 1 && root.nodeType !== 9 && root.nodeType !== 11) return;
        if (root.nodeType === 1) {
            if (shouldSkip(root)) return;
            translateAttrs(root);
        }
        var walker = document.createTreeWalker(root, NodeFilter.SHOW_TEXT | NodeFilter.SHOW_ELEMENT, {
            acceptNode: function (n) {
                if (n.nodeType === 1 && shouldSkip(n)) return NodeFilter.FILTER_REJECT;
                return NodeFilter.FILTER_ACCEPT;
            }
        });
        var n;
        if (root.nodeType === 1 && root.childNodes.length === 0) return;
        // root's own attrs already handled; walker starts at root children
        var first = root.nodeType === 9 ? root.documentElement : root;
        if (root.nodeType === 9 && first) { walkChild(first); return; }
        walkChild(root);
        function walkChild(base) {
            var w = document.createTreeWalker(base, NodeFilter.SHOW_TEXT | NodeFilter.SHOW_ELEMENT, {
                acceptNode: function (n2) {
                    if (n2.nodeType === 1 && shouldSkip(n2)) return NodeFilter.FILTER_REJECT;
                    return NodeFilter.FILTER_ACCEPT;
                }
            });
            var cur = base;
            var node;
            // translate children only, base itself handled outside
            var child = base.firstChild;
            while (child) {
                if (child.nodeType === 3) translateTextNode(child);
                else if (child.nodeType === 1 && !shouldSkip(child)) {
                    translateAttrs(child);
                    var tw = document.createTreeWalker(child, NodeFilter.SHOW_TEXT | NodeFilter.SHOW_ELEMENT, {
                        acceptNode: function (n2) {
                            if (n2.nodeType === 1 && shouldSkip(n2)) return NodeFilter.FILTER_REJECT;
                            return NodeFilter.FILTER_ACCEPT;
                        }
                    });
                    var t = tw.nextNode();
                    while (t) {
                        if (t.nodeType === 3) translateTextNode(t);
                        else translateAttrs(t);
                        t = tw.nextNode();
                    }
                }
                child = child.nextSibling;
            }
        }
    }
    function applyLanguageNow() {
        curDict = dictFor(dtLang);
        try { window.__DT_LANG = dtLang; } catch (e) {}
        try { document.documentElement.lang = dtLang; } catch (e) {}
        if (!document.body) return;
        if (observer) observer.disconnect();
        try { walk(document.documentElement); } catch (e) {}
        if (observer && document.body) {
            observer.observe(document.body, { childList: true, subtree: true, characterData: true, attributes: true, attributeFilter: ['placeholder', 'title', 'aria-label', 'alt'] });
        }
        try { window.dispatchEvent(new CustomEvent('dt-language', { detail: { lang: dtLang } })); } catch (e) {}
    }
    function applyLanguage(lang, done) {
        if (!I18N) { if (typeof done === 'function') done(); return; }
        var seq = ++applySeq;
        var def = (I18N && I18N.default) || 'en';
        var wanted = dtLang || def;
        if (typeof lang === 'string' && lang) {
            var lc = lang.trim().toLowerCase();
            wanted = langExists(lc) ? lc : def;
        } else if (!langExists(wanted)) {
            wanted = def;
        }
        if (wanted !== 'ru' && !dictFor(wanted)) {
            loadLangDict(wanted, function (ok) {
                if (seq !== applySeq) return;
                var finalLang = wanted;
                if (!ok) {
                    if (dictFor(def) || def === 'ru') finalLang = def;
                    else if (langExists(def)) finalLang = def;
                    else finalLang = 'ru';
                }
                dtLang = finalLang;
                applyLanguageNow();
                if (typeof done === 'function') done();
            });
            return;
        }
        dtLang = wanted;
        applyLanguageNow();
        if (typeof done === 'function') done();
    }
    function startObserver() {
        if (observer || typeof MutationObserver === 'undefined') return;
        observer = new MutationObserver(function (mutations) {
            if (observing) return;
            observing = true;
            try {
                for (var i = 0; i < mutations.length; i++) {
                    var m = mutations[i];
                    if (m.type === 'characterData') {
                        translateTextNode(m.target);
                    } else if (m.type === 'attributes') {
                        translateAttrs(m.target);
                    } else if (m.type === 'childList') {
                        for (var j = 0; j < m.addedNodes.length; j++) {
                            var n = m.addedNodes[j];
                            if (n.nodeType === 3) translateTextNode(n);
                            else if (n.nodeType === 1 && !shouldSkip(n)) {
                                translateAttrs(n);
                                try { walk(n); } catch (e) {}
                            }
                        }
                    }
                }
            } catch (e) {}
            observing = false;
            if (observer && document.body) {
                observer.observe(document.body, { childList: true, subtree: true, characterData: true, attributes: true, attributeFilter: ['placeholder', 'title', 'aria-label', 'alt'] });
            }
        });
        if (document.body) observer.observe(document.body, { childList: true, subtree: true, characterData: true, attributes: true, attributeFilter: ['placeholder', 'title', 'aria-label', 'alt'] });
    }
    function bootI18n() {
        if (!I18N) return;
        applyLanguage(dtLang, startObserver);
    }
    if (document.readyState === 'loading') {
        document.addEventListener('DOMContentLoaded', bootI18n, { once: true });
    } else {
        setTimeout(bootI18n, 0);
    }

    window.DT = {
        bootState: bootState,
        applyTheme: applyTheme,
        toast: toast,
        connect: connect,
        esc: esc,
        applyLanguage: applyLanguage,
        t: tr,
        locale: locale,
        lang: function () { return dtLang; },
        fmtNum: fmtNum,
        fmtBytes: fmtBytes,
        fmtTime: fmtTime,
        hostOf: hostOf,
        siteLetter: siteLetter,
        icon: icon
    };
})();
