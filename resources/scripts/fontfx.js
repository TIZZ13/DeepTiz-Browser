/* DeepTiz Browser — глобальная подмена шрифта на сайтах (FontFace API + adoptedStyleSheets) */
(function () {
    'use strict';
    if (window.__dtFontLoaded) return;
    window.__dtFontLoaded = true;

    if (/https?:$/i.test(location.protocol)) {
        var _h = (location.hostname || '').toLowerCase();
        var _p = (location.pathname || '').toLowerCase();
        if (/(captcha|recaptcha|hcaptcha|turnstile|arkose|funcaptcha|geetest|challenge-platform|challenges\.cloudflare\.com|yandexcloud\.net)/i.test(_h) ||
            /(captcha|recaptcha|hcaptcha|turnstile|arkose|funcaptcha|geetest|challenge-platform|\/cdn-cgi\/challenge-platform|\/sorry(\/|$))/i.test(_p)) return;
    }

    var cfg = /*__CONFIG__*/;
    var sheet = null;
    var styleEl = null;
    var face = null;
    var currentId = '';

    function decodeB64(b64) {
        var bin = atob(b64);
        var len = bin.length;
        var bytes = new Uint8Array(len);
        for (var i = 0; i < len; i++) bytes[i] = bin.charCodeAt(i);
        return bytes;
    }

    function drop() {
        if (sheet) {
            try {
                document.adoptedStyleSheets = document.adoptedStyleSheets.filter(function (s) { return s !== sheet; });
            } catch (e) {}
            sheet = null;
        }
        if (styleEl && styleEl.parentNode) {
            try { styleEl.parentNode.removeChild(styleEl); } catch (e) {}
        }
        styleEl = null;
        if (face) {
            try { document.fonts.delete(face); } catch (e) {}
            face = null;
        }
    }

    function apply(next) {
        if (!next || typeof next !== 'object') return;
        var id = next.id || 'inter';
        var enabled = !!next.enabled && !!next.data && id !== 'inter';
        if (location.protocol === 'deeptiz:' && document.documentElement) {
            var iStack = id === 'inter'
                ? "'Inter', 'Noto Sans', system-ui, -apple-system, sans-serif"
                : "'DT-" + id + "', 'Inter', 'Noto Sans', system-ui, -apple-system, sans-serif";
            document.documentElement.style.setProperty('--font', iStack);
            document.documentElement.setAttribute('data-font', id);
        }
        if (!enabled) {
            drop();
            currentId = id;
            return;
        }
        if (id === currentId && (sheet || styleEl) && face) return;
        drop();
        currentId = id;
        var fam = 'DTUserFont_' + id;
        try {
            var faceObj = new FontFace(fam, decodeB64(next.data).buffer);
            face = faceObj;
            faceObj.load().then(function (loaded) {
                if (face !== faceObj) return;
                try { document.fonts.add(loaded); } catch (e) {}
            }).catch(function () {});
        } catch (e) { return; }
        var stack = "'" + fam + "', 'Inter', -apple-system, BlinkMacSystemFont, 'Segoe UI', sans-serif";
        // Не трогаем иконочные шрифты (FontAwesome/Material/и т.п.) и SVG,
        // а также элементы предпросмотра шрифтов в настройках.
        var css = "html,body,body *:not(i):not(svg):not(svg *):not([data-dt-keep-font]):not([class*='icon' i]):not([class*='symbol' i]):not([class*='fa-']):not([class*='material' i]):not([class*='glyph' i]):not([class*='emoji' i]),input,textarea,select,button,[contenteditable='true'],[contenteditable='']{font-family:" + stack + " !important;}";
        try {
            if (window.CSSStyleSheet && 'adoptedStyleSheets' in document) {
                var s = new CSSStyleSheet();
                s.replaceSync(css);
                document.adoptedStyleSheets = document.adoptedStyleSheets.concat([s]);
                sheet = s;
            } else {
                var el = document.createElement('style');
                el.id = 'dt-user-font-style';
                el.textContent = css;
                (document.head || document.documentElement).appendChild(el);
                styleEl = el;
            }
        } catch (e) {
            try {
                var el2 = document.createElement('style');
                el2.id = 'dt-user-font-style';
                el2.textContent = css;
                (document.head || document.documentElement).appendChild(el2);
                styleEl = el2;
            } catch (e2) {}
        }
    }

    window.__dtFontSet = apply;
    try { apply(cfg); } catch (e) {}
})();
