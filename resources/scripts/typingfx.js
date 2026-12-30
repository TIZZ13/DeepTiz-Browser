/* DeepTiz Browser — global typing animation + key sounds (all sites / frames) */
(function () {
    'use strict';
    if (window.__dtTypingLoaded) return;
    window.__dtTypingLoaded = true;

    var cfg = /*__CONFIG__*/;
    var INTERNAL = location.protocol === 'deeptiz:';
    if (/https?:$/i.test(location.protocol)) {
        var _h = (location.hostname || '').toLowerCase();
        var _p = (location.pathname || '').toLowerCase();
        if (/(captcha|recaptcha|hcaptcha|turnstile|arkose|funcaptcha|geetest|challenge-platform|challenges\.cloudflare\.com|yandexcloud\.net)/i.test(_h) ||
            /(captcha|recaptcha|hcaptcha|turnstile|arkose|funcaptcha|geetest|challenge-platform|\/cdn-cgi\/challenge-platform|\/sorry(\/|$))/i.test(_p)) return;
    }
    var STYLE_ID = 'dt-typing-styles';

    function ensureStyle() {
        if (document.getElementById(STYLE_ID)) return;
        var parent = document.head || document.documentElement;
        if (!parent) return;
        var css = [
            'input.dt-typing-on,textarea.dt-typing-on{-webkit-text-fill-color:transparent!important;caret-color:transparent!important;}',
            '.dt-type-mirror{position:fixed!important;z-index:2147483646!important;pointer-events:none!important;overflow:hidden!important;background:transparent!important;border:0!important;margin:0!important;box-sizing:border-box!important;contain:layout style paint!important;}',
            '.dt-type-mirror .dt-mirror-inner{position:absolute!important;pointer-events:none!important;will-change:transform!important;transform-origin:0 0!important;}',
            '.dt-type-mirror .dt-tcaret{display:inline-block!important;width:1.5px!important;min-width:1.5px!important;height:1.18em!important;vertical-align:text-bottom!important;margin:0 -0.75px!important;background:currentColor!important;border-radius:1px!important;animation:dtCaretBlink 1.05s steps(1) infinite!important;}',
            '@keyframes dtCaretBlink{0%,55%{opacity:1}56%,100%{opacity:0}}',
            '@keyframes dtRise{from{opacity:0;transform:translateY(.30em) scale(.92)}to{opacity:1;transform:none}}',
            '@keyframes dtWave{0%{opacity:0;transform:translateY(.48em) scale(.88)}55%{opacity:1;transform:translateY(-.20em) scale(1.06)}100%{opacity:1;transform:none}}',
            '@keyframes dtPop{0%{opacity:0;transform:scale(.35) translateY(.12em)}62%{opacity:1;transform:scale(1.24) translateY(-.05em)}100%{opacity:1;transform:scale(1)}}',
            '@keyframes dtType{from{opacity:1;clip-path:inset(0 100% 0 0)}to{opacity:1;clip-path:inset(0 0 0 0)}}',
            '@keyframes dtGlow{0%{opacity:0;filter:blur(4px);text-shadow:0 0 .55em currentColor}55%{opacity:1;filter:blur(0);text-shadow:0 0 .35em currentColor}100%{opacity:1;filter:blur(0);text-shadow:0 0 0 transparent}}',
            '.dt-type-mirror[data-style="rise"] .dt-tch.dt-new{display:inline-block!important;animation:dtRise .17s cubic-bezier(.2,.8,.2,1) both!important;}',
            '.dt-type-mirror[data-style="wave"] .dt-tch.dt-new{display:inline-block!important;animation:dtWave .30s cubic-bezier(.25,.8,.3,1) both!important;}',
            '.dt-type-mirror[data-style="pop"] .dt-tch.dt-new{display:inline-block!important;animation:dtPop .24s cubic-bezier(.2,1.25,.4,1) both!important;}',
            '.dt-type-mirror[data-style="typewriter"] .dt-tch.dt-new{display:inline-block!important;animation:dtType .20s steps(5,end) both!important;}',
            '.dt-type-mirror[data-style="glow"] .dt-tch.dt-new{display:inline-block!important;animation:dtGlow .34s ease-out both!important;}',
            '@media (prefers-reduced-motion: reduce){.dt-type-mirror .dt-tch.dt-new{animation:none!important}}'
        ].join('');
        // Constructable Stylesheet не блокируется CSP style-src (Google, YouTube и др.),
        // в отличие от обычного <style>. Это важно для работы оверлея на сайтах.
        try {
            if (window.CSSStyleSheet && 'adoptedStyleSheets' in document) {
                var sheet = new CSSStyleSheet();
                sheet.replaceSync(css);
                document.adoptedStyleSheets = document.adoptedStyleSheets.concat([sheet]);
                var marker = document.createElement('meta');
                marker.id = STYLE_ID;
                marker.setAttribute('data-dt', 'adopted');
                parent.appendChild(marker);
                return;
            }
        } catch (e) {}
        var st = document.createElement('style');
        st.id = STYLE_ID;
        st.textContent = css;
        parent.appendChild(st);
    }
    if (document.readyState === 'loading') {
        document.addEventListener('DOMContentLoaded', ensureStyle, { once: true });
    } else ensureStyle();
    // If another script replaced head later, ensure style again lazily.
    setTimeout(ensureStyle, 1200);

    /* ------------------------------- Sound engine ------------------------------ */
    var audioCtx = null;
    var noiseBuf = null;

    function getCtx() {
        if (!cfg.sound || !(cfg.volume > 0)) return null;
        try {
            if (!audioCtx) {
                var AC = window.AudioContext || window.webkitAudioContext;
                if (!AC) return null;
                audioCtx = new AC();
            }
            if (audioCtx.state === 'suspended') audioCtx.resume();
            return audioCtx;
        } catch (e) { return null; }
    }

    function getNoise(ctx) {
        if (noiseBuf && noiseBuf.sampleRate === ctx.sampleRate) return noiseBuf;
        var len = Math.floor(ctx.sampleRate * 0.12);
        noiseBuf = ctx.createBuffer(1, len, ctx.sampleRate);
        var d = noiseBuf.getChannelData(0);
        for (var i = 0; i < len; i++) d[i] = Math.random() * 2 - 1;
        return noiseBuf;
    }

    function tone(ctx, type, f0, f1, dur, gain, delay) {
        var t = ctx.currentTime + (delay || 0);
        var o = ctx.createOscillator();
        var g = ctx.createGain();
        o.type = type;
        o.frequency.setValueAtTime(Math.max(20, f0), t);
        o.frequency.exponentialRampToValueAtTime(Math.max(20, f1), t + dur);
        g.gain.setValueAtTime(0.0001, t);
        g.gain.exponentialRampToValueAtTime(Math.max(0.0002, gain), t + 0.004);
        g.gain.exponentialRampToValueAtTime(0.0001, t + dur);
        o.connect(g); g.connect(ctx.destination);
        o.start(t); o.stop(t + dur + 0.02);
    }

    function noiseHit(ctx, filterType, freq, q, dur, gain, delay) {
        var t = ctx.currentTime + (delay || 0);
        var src = ctx.createBufferSource();
        src.buffer = getNoise(ctx);
        var f = ctx.createBiquadFilter();
        f.type = filterType;
        f.frequency.setValueAtTime(freq, t);
        f.Q.setValueAtTime(q || 0.7, t);
        var g = ctx.createGain();
        g.gain.setValueAtTime(0.0001, t);
        g.gain.exponentialRampToValueAtTime(Math.max(0.0002, gain), t + 0.002);
        g.gain.exponentialRampToValueAtTime(0.0001, t + dur);
        src.connect(f); f.connect(g); g.connect(ctx.destination);
        src.start(t); src.stop(t + dur + 0.02);
    }

    function playKeySound(key, ev) {
        if (!cfg.sound || !(cfg.volume > 0)) return;
        var ctx = getCtx();
        if (!ctx) return;
        var v = Math.pow(Math.max(0, Math.min(1, cfg.volume)), 0.8);
        var amp = v * 2.8;
        var kind = cfg.soundKind || 'creamy';
        var isSpace = key === ' ';
        var isBack = key === 'Backspace';
        var isEnter = key === 'Enter';
        var mul = isSpace ? 1.12 : (isBack ? 0.86 : (isEnter ? 1.2 : 1));
        if (ev && ev.shiftKey) mul *= 1.06;
        if (kind === 'mechanical') {
            noiseHit(ctx, 'bandpass', 2500 + Math.random() * 500, 1.4, 0.022, 0.11 * amp * mul);
            tone(ctx, 'square', 940 + Math.random() * 80, 560, 0.02, 0.045 * amp * mul);
        } else if (kind === 'typewriter') {
            noiseHit(ctx, 'bandpass', 1350 + Math.random() * 220, 0.9, 0.045, 0.12 * amp * mul);
            tone(ctx, 'triangle', 230 + Math.random() * 20, 105, 0.055, 0.10 * amp * mul);
            noiseHit(ctx, 'highpass', 3200, 0.6, 0.012, 0.035 * amp, 0.03);
        } else if (kind === 'pop') {
            tone(ctx, 'sine', 330 + Math.random() * 50, 760 + Math.random() * 90, 0.065, 0.12 * amp * mul);
            noiseHit(ctx, 'lowpass', 1200, 0.5, 0.012, 0.025 * amp);
        } else if (kind === 'wood') {
            tone(ctx, 'triangle', 225 + Math.random() * 24, 96, 0.06, 0.13 * amp * mul);
            noiseHit(ctx, 'lowpass', 430, 0.6, 0.032, 0.055 * amp * mul);
        } else { // creamy
            noiseHit(ctx, 'lowpass', 680 + Math.random() * 90, 0.6, 0.03, 0.065 * amp * mul);
            tone(ctx, 'sine', 172 + Math.random() * 22, 76, 0.058, 0.13 * amp * mul);
        }
    }

    function isEditableSoundTarget(t) {
        if (!t || !t.tagName) return false;
        var tag = t.tagName;
        if (tag === 'TEXTAREA') return !t.disabled;
        if (tag === 'INPUT') {
            var type = (t.type || 'text').toLowerCase();
            return !t.disabled && ['button', 'checkbox', 'radio', 'submit', 'reset', 'range', 'color', 'file', 'image', 'hidden'].indexOf(type) < 0;
        }
        return !!t.isContentEditable;
    }

    document.addEventListener('keydown', function (e) {
        if (e.ctrlKey || e.metaKey || e.altKey) return;
        if (!isEditableSoundTarget(e.target)) return;
        var k = e.key;
        if (!(k && (k.length === 1 || k === 'Backspace' || k === 'Enter'))) return;
        if (e.keyCode === 229) return; // IME composition — не щёлкаем на каждый слог
        try { playKeySound(k, e); } catch (err) {}
    }, true);

    /* ------------------------ Visual overlay for inputs ------------------------ */
    var activeEl = null;
    var mirror = null;
    var mirrorInner = null;
    var prevValue = '';
    var mirrorStyle = '';
    var scrollX = 0;
    var syncQueued = false;
    var measureEl = null;
    var lastInputAt = 0;
    var pausedForSelection = false;
    var trackRaf = 0;
    var trackKey = '';
    var trackTick = 0;

    function measureWidth(text, cs) {
        if (!measureEl) {
            measureEl = document.createElement('span');
            measureEl.style.cssText = 'position:fixed!important;left:-10000px!important;top:-10000px!important;visibility:hidden!important;white-space:pre!important;pointer-events:none!important;';
            (document.body || document.documentElement).appendChild(measureEl);
        }
        measureEl.style.fontFamily = cs.fontFamily;
        measureEl.style.fontSize = cs.fontSize;
        measureEl.style.fontWeight = cs.fontWeight;
        measureEl.style.fontStyle = cs.fontStyle;
        measureEl.style.letterSpacing = cs.letterSpacing;
        measureEl.textContent = text;
        return measureEl.getBoundingClientRect().width;
    }

    function isInternalTypingTarget(el) {
        return !!el && (el.id === 'typingPreview'
            || (el.classList && (el.classList.contains('dtw-note-input')
                || el.classList.contains('dtw-ai-input'))));
    }

    function isTransparentColor(v) {
        if (!v) return false;
        if (v === 'transparent') return true;
        var m = /^rgba?\(([^)]+)\)$/.exec(v);
        if (!m) return false;
        var parts = m[1].split(',');
        return parts.length >= 4 && parseFloat(parts[3]) === 0;
    }

    function isMirrorTargetVisible(el) {
        if (!el || !el.isConnected || !el.getClientRects || !el.getClientRects().length) return false;
        if (el.getAttribute && el.getAttribute('aria-hidden') === 'true') return false;
        var vw = window.innerWidth || document.documentElement.clientWidth || 0;
        var vh = window.innerHeight || document.documentElement.clientHeight || 0;
        var r = el.getBoundingClientRect();
        if (r.width < 8 || r.height < 6) return false;
        if (r.right <= 0 || r.bottom <= 0 || (vw > 0 && r.left >= vw) || (vh > 0 && r.top >= vh)) return false;
        for (var p = el; p && p.nodeType === 1; p = p.parentElement) {
            if (p.getAttribute && p.getAttribute('aria-hidden') === 'true') return false;
            var pcs = getComputedStyle(p);
            if (pcs.display === 'none' || pcs.visibility === 'hidden' || pcs.visibility === 'collapse') return false;
            var op = parseFloat(pcs.opacity);
            if (!isNaN(op) && op <= 0.01) return false;
        }
        var cs = getComputedStyle(el);
        var fill = cs.webkitTextFillColor || cs.getPropertyValue('-webkit-text-fill-color');
        // While our own overlay is active the input's text fill is deliberately
        // transparent (dt-typing-on) — never treat that as an invisible field.
        if (el.classList && el.classList.contains('dt-typing-on')) {
            return !isTransparentColor(cs.color) || !isTransparentColor(fill);
        }
        if (isTransparentColor(cs.color) && isTransparentColor(fill)) return false;
        return true;
    }

    function isMirrorEligible(el) {
        if (!el || !el.tagName) return false;
        if (INTERNAL && !isInternalTypingTarget(el)) return false;
        var tag = el.tagName;
        if (tag !== 'TEXTAREA' && tag !== 'INPUT') return false;
        if (el.readOnly || el.disabled) return false;
        if (tag === 'INPUT') {
            var type = (el.type || 'text').toLowerCase();
            if (['text', 'search', 'email', 'url', 'tel'].indexOf(type) < 0) return false;
        }
        // Hidden/offscreen/clipboard textareas (used by rich composers such as
        // Google AI Mode) must never get the overlay: their rect sits at the
        // top-left of the page, making typed text appear outside the visible input.
        return isMirrorTargetVisible(el);
    }

    function createCaret() {
        var c = document.createElement('span');
        c.className = 'dt-tcaret';
        return c;
    }

    function copyMirrorStyle(el) {
        var cs = getComputedStyle(el);
        var m = mirror, inner = mirrorInner;
        var rect = el.getBoundingClientRect();
        var px = function (v) { return parseFloat(v) || 0; };
        var bl = px(cs.borderLeftWidth), br = px(cs.borderRightWidth);
        var bt = px(cs.borderTopWidth), bb = px(cs.borderBottomWidth);
        var pl = px(cs.paddingLeft), pr = px(cs.paddingRight);
        var pt = px(cs.paddingTop), pb = px(cs.paddingBottom);
        var isTa = el.tagName === 'TEXTAREA';
        m.style.left = rect.left + 'px';
        m.style.top = rect.top + 'px';
        m.style.width = rect.width + 'px';
        m.style.height = rect.height + 'px';
        m.style.borderRadius = cs.borderRadius;
        m.style.color = cs.color;
        m.style.direction = cs.direction;
        m.style.fontFamily = cs.fontFamily;
        m.style.fontSize = cs.fontSize;
        m.style.fontWeight = cs.fontWeight;
        m.style.fontStyle = cs.fontStyle;
        m.style.fontVariant = cs.fontVariant;
        m.style.letterSpacing = cs.letterSpacing;
        m.style.lineHeight = cs.lineHeight;
        m.style.textTransform = cs.textTransform;
        m.style.textAlign = cs.textAlign;
        m.style.textIndent = cs.textIndent;

        // Перенос строк как у самого поля. У textarea белый список Chrome
        // зависит от wrap/строк и может меняться скриптами сайта (Google).
        var ws = (cs.whiteSpace || 'normal');
        var noWrap = false;
        if (isTa) {
            var wrapAttr = (el.getAttribute('wrap') || '').toLowerCase();
            if (wrapAttr === 'off') ws = 'pre';
            else if (ws === 'nowrap' || ws === 'pre') ws = (ws === 'nowrap' ? 'nowrap' : 'pre');
            else if (ws === 'normal') ws = 'pre-wrap';
            noWrap = (ws === 'pre' || ws === 'nowrap');
        } else {
            noWrap = true;
        }
        inner.style.whiteSpace = noWrap ? 'pre' : ws;
        inner.style.overflowWrap = isTa ? (cs.overflowWrap && cs.overflowWrap !== 'normal' ? cs.overflowWrap : 'break-word') : 'normal';
        inner.style.wordBreak = isTa ? (cs.wordBreak || 'normal') : 'normal';
        inner.style.left = (bl + pl) + 'px';
        inner.style.right = noWrap ? 'auto' : (br + pr) + 'px';

        var lh = cs.lineHeight;
        var lhPx = px(lh);
        if (!lhPx) lhPx = px(cs.fontSize) * 1.2;
        var top = bt + pt;
        if (!isTa) {
            // Однострочный input центрирует строку по вертикали внутри content-box.
            var contentH = rect.height - bt - bb - pt - pb;
            if (contentH > lhPx) top += (contentH - lhPx) / 2;
        }
        inner.style.top = top + 'px';
        m.classList.toggle('dt-ta', isTa);
        m.classList.toggle('dt-wrap', !noWrap);
    }

    function trackLoop() {
        trackRaf = 0;
        if (!activeEl) return;
        if (!document.contains(activeEl)) { deactivate(); return; }
        var el = activeEl;
        var r = el.getBoundingClientRect();
        if (r.width < 8 || r.height < 6 || r.right <= 0 || r.bottom <= 0
            || r.left >= (window.innerWidth || 0) || r.top >= (window.innerHeight || 0)) {
            deactivate();
            return;
        }
        var key = r.left.toFixed(1) + ',' + r.top.toFixed(1) + ',' + r.width.toFixed(1) + ',' + r.height.toFixed(1)
                + ',' + (el.scrollLeft || 0) + ',' + (el.scrollTop || 0);
        trackTick++;
        if (trackTick % 15 === 0 && !isMirrorTargetVisible(el)) { deactivate(); return; }
        if (!pausedForSelection && (key !== trackKey || trackTick % 15 === 0)) {
            var scrollChanged = key !== trackKey;
            trackKey = key;
            copyMirrorStyle(el);
            if (scrollChanged) syncScroll();
        }
        trackRaf = requestAnimationFrame(trackLoop);
    }

    function startTrack() {
        trackKey = '';
        trackTick = 0;
        if (!trackRaf) trackRaf = requestAnimationFrame(trackLoop);
    }

    function stopTrack() {
        if (trackRaf) cancelAnimationFrame(trackRaf);
        trackRaf = 0;
        trackKey = '';
    }

    function syncScroll() {
        if (!activeEl || !mirror || !mirrorInner) return;
        if (!document.contains(activeEl)) { deactivate(); return; }
        var el = activeEl;
        if (el.tagName === 'TEXTAREA') {
            mirrorInner.style.transform = 'translate(' + (-(el.scrollLeft || 0)) + 'px,' + (-(el.scrollTop || 0)) + 'px)';
            return;
        }
        var cs = getComputedStyle(el);
        var padL = (parseFloat(cs.paddingLeft) || 0) + (parseFloat(cs.borderLeftWidth) || 0);
        var padR = (parseFloat(cs.paddingRight) || 0) + (parseFloat(cs.borderRightWidth) || 0);
        var contentW = Math.max(4, el.clientWidth - padL - padR);
        var pos = (el.selectionStart !== null && el.selectionStart !== undefined) ? el.selectionStart : el.value.length;
        var caretX = measureWidth(el.value.slice(0, pos), cs);
        if (caretX < scrollX + 1) scrollX = Math.max(0, caretX - 2);
        else if (caretX > scrollX + contentW - 2) scrollX = Math.max(0, caretX - contentW + 2);
        if (el.value.length === 0) scrollX = 0;
        mirrorInner.style.transform = 'translate(' + (-scrollX) + 'px,0px)';
    }

    function rebuildMirror(insStart, insEnd) {
        if (!mirrorInner || !activeEl) return;
        var el = activeEl;
        var v = el.value;
        mirrorInner.textContent = '';
        if (!v) {
            mirror.style.display = 'none';
            el.classList.remove('dt-typing-on');
            prevValue = v;
            return;
        }
        mirror.style.display = activeEl.tagName === 'INPUT' ? 'flex' : 'block';
        el.classList.add('dt-typing-on');
        var frag = document.createDocumentFragment();
        var selStart = el.selectionStart;
        var selEnd = el.selectionEnd;
        var collapsed = (selStart !== null && selStart === selEnd && document.activeElement === el);
        var caretPos = collapsed ? selStart : -1;
        var max = v.length;
        if (max <= 2500) {
            for (var i = 0; i < max;) {
                if (caretPos === i) frag.appendChild(createCaret());
                var code = v.charCodeAt(i);
                var step = (code >= 0xD800 && code <= 0xDBFF && i + 1 < max) ? 2 : 1;
                var ch = v.substr(i, step);
                if (insStart >= 0 && i >= insStart && i < insEnd) {
                    var sp = document.createElement('span');
                    sp.className = 'dt-tch dt-new';
                    sp.textContent = ch;
                    if (insEnd - insStart > 1) {
                        var idx = Math.max(0, i - insStart);
                        sp.style.animationDelay = Math.min(120, idx * 16) + 'ms';
                    }
                    frag.appendChild(sp);
                } else {
                    frag.appendChild(document.createTextNode(ch));
                }
                i += step;
            }
            if (caretPos >= max) frag.appendChild(createCaret());
        } else {
            frag.appendChild(document.createTextNode(v));
            if (caretPos >= 0) frag.appendChild(createCaret());
        }
        mirrorInner.appendChild(frag);
        prevValue = v;
    }

    function queueSync() {
        if (syncQueued || !activeEl) return;
        syncQueued = true;
        requestAnimationFrame(function () {
            syncQueued = false;
            if (!activeEl) return;
            if (!document.contains(activeEl)) { deactivate(); return; }
            copyMirrorStyle(activeEl);
            syncScroll();
        });
    }

    function ensureMirror() {
        if (mirror) return;
        mirror = document.createElement('div');
        mirror.className = 'dt-type-mirror';
        mirrorInner = document.createElement('div');
        mirrorInner.className = 'dt-mirror-inner';
        mirror.appendChild(mirrorInner);
        mirror.style.display = 'none';
        (document.body || document.documentElement).appendChild(mirror);
    }

    function activate(el) {
        if (!cfg.animate || !isMirrorEligible(el)) return;
        if (activeEl === el) return;
        if (activeEl) deactivate();
        activeEl = el;
        prevValue = el.value || '';
        scrollX = 0;
        mirrorStyle = cfg.style || 'rise';
        ensureMirror();
        if (mirror) {
            mirror.setAttribute('data-style', mirrorStyle);
            mirror.style.display = 'none';
        }
        queueSync();
        if (el.value) rebuildMirror(-1, -1);
        queueSync();
        startTrack();
    }

    function deactivate() {
        if (activeEl) activeEl.classList.remove('dt-typing-on');
        if (mirror) { mirror.style.display = 'none'; mirror.remove(); mirror = null; mirrorInner = null; }
        activeEl = null;
        prevValue = '';
        scrollX = 0;
        pausedForSelection = false;
        stopTrack();
    }

    function handleInput(el) {
        if (!el || el !== activeEl) return;
        lastInputAt = Date.now();
        pausedForSelection = false;
        var v = el.value || '';
        if (v.length > 4000) {
            if (mirror) mirror.style.display = 'none';
            el.classList.remove('dt-typing-on');
            prevValue = v;
            return;
        }
        var insStart = -1, insEnd = -1;
        var it = '';
        try { it = el.ownerDocument.defaultView && el.ownerDocument.defaultView.event ? '' : ''; } catch (e) {}
        if (v.length > prevValue.length) {
            var grew = v.length - prevValue.length;
            if (grew <= 3) {
                var p = 0, mx = Math.min(prevValue.length, v.length);
                while (p < mx && prevValue.charCodeAt(p) === v.charCodeAt(p)) p++;
                var s = 0;
                while (s < prevValue.length - p && s < v.length - p &&
                       prevValue.charCodeAt(prevValue.length - 1 - s) === v.charCodeAt(v.length - 1 - s)) s++;
                insStart = p;
                insEnd = v.length - s;
                if (insEnd <= insStart) { insStart = -1; insEnd = -1; }
            }
        }
        rebuildMirror(insStart, insEnd);
        queueSync();
    }

    document.addEventListener('focusin', function (e) {
        if (!cfg.animate) return;
        var t = e.target;
        if (INTERNAL && !isInternalTypingTarget(t)) return;
        if (!isMirrorEligible(t)) return;
        activate(t);
    }, true);

    document.addEventListener('focusout', function (e) {
        if (e.target && e.target === activeEl) {
            var el = e.target;
            setTimeout(function () { if (activeEl === el && document.activeElement !== el) deactivate(); }, 0);
        }
    }, true);

    document.addEventListener('input', function (e) {
        if (INTERNAL && !isInternalTypingTarget(e.target)) return;
        if (e.target === activeEl) handleInput(e.target);
    }, true);

    document.addEventListener('keyup', function (e) {
        if (e.target === activeEl) queueSync();
    }, true);
    document.addEventListener('click', function (e) {
        if (e.target === activeEl) queueSync();
    }, true);
    document.addEventListener('selectionchange', function () {
        if (!activeEl) return;
        if (document.activeElement !== activeEl) { deactivate(); return; }
        if (Date.now() - lastInputAt < 90) { queueSync(); return; }
        var hasSel = activeEl.selectionStart !== null && activeEl.selectionEnd !== null
                     && activeEl.selectionStart !== activeEl.selectionEnd;
        if (hasSel) {
            // При выделении текста показываем нативное выделение сайта без оверлея.
            pausedForSelection = true;
            activeEl.classList.remove('dt-typing-on');
            if (mirror) mirror.style.display = 'none';
            return;
        }
        if (pausedForSelection) pausedForSelection = false;
        // Перерисовать курсор/выделение без анимации.
        rebuildMirror(-1, -1);
        queueSync();
    }, true);
    document.addEventListener('scroll', function (e) {
        if (activeEl && (e.target === activeEl || e.target === document || e.target === document.documentElement || e.target === document.body)) queueSync();
    }, true);
    window.addEventListener('scroll', queueSync, true);
    window.addEventListener('resize', queueSync, true);
    document.addEventListener('visibilitychange', function () {
        if (document.hidden) stopTrack();
        else if (activeEl) startTrack();
    }, true);

    window.__dtTypingSet = function (next) {
        if (!next || typeof next !== 'object') return;
        var wasAnimate = !!cfg.animate;
        cfg.animate = !!next.animate;
        cfg.style = next.style || 'rise';
        cfg.sound = !!next.sound;
        cfg.soundKind = next.soundKind || 'creamy';
        cfg.volume = Math.max(0, Math.min(1, Number(next.volume) || 0));
        if (mirror) mirror.setAttribute('data-style', cfg.style);
        if (!cfg.animate) deactivate();
        else if (!wasAnimate) {
            var ae = document.activeElement;
            if (isMirrorEligible(ae)) activate(ae);
        }
        if (!cfg.sound && audioCtx && audioCtx.state === 'running') {
            try { audioCtx.suspend(); } catch (e) {}
        }
    };
})();
