/* DeepTiz Browser — перетаскиваемые виджеты новой вкладки */
(function () {
    'use strict';
    if (window.__dtWidgetsLoaded) return;
    window.__dtWidgetsLoaded = true;
    if (window.top !== window.self) return;

    var IDS = ['clock', 'calendar', 'quote', 'day', 'focus', 'stopwatch', 'note', 'countdown'];
    var QUOTES = [
        { text: 'Простота — предельная форма изысканности.', author: 'Леонардо да Винчи' },
        { text: 'Лучший способ предсказать будущее — создать его.', author: 'Питер Друкер' },
        { text: 'Мы то, что мы делаем постоянно. Совершенство — не действие, а привычка.', author: 'Аристотель' },
        { text: 'Тот, кто хочет — ищет возможности, кто не хочет — ищет причины.', author: 'Сократ' },
        { text: 'Всё гениальное просто, и всё простое гениально.', author: 'Иосиф Бродский' },
        { text: 'Сначала делай то, что необходимо, потом — то, что возможно, и вдруг ты делаешь невозможное.', author: 'Франциск Ассизский' },
        { text: 'Тишина — это язык, который понимает каждый.', author: 'DeepTiz' }
    ];
    var MONTHS = ['Январь', 'Февраль', 'Март', 'Апрель', 'Май', 'Июнь', 'Июль', 'Август', 'Сентябрь', 'Октябрь', 'Ноябрь', 'Декабрь'];
    var WEEK = ['Пн', 'Вт', 'Ср', 'Чт', 'Пт', 'Сб', 'Вс'];
    var RING_C = 2 * Math.PI * 32;

    var layer = null;
    var built = false;
    var els = {};
    var pendingCfg = null;
    var current = { enabled: true };
    var customLayout = false;
    var layout = {};
    var lastLayoutStr = null;
    var ownLayout = '';
    var hiddenIds = {};
    var hiddenSig = '';
    var COLLISION_GAP = 6;
    var dragging = null;
    var saveTimer = null;
    var resizeTimer = null;
    var rafId = 0;
    var quoteIdx = 0;
    var quoteLast = 0;
    var dayLast = 0;
    var calView = null;
    var noteSaveTimer = null;
    var focusState = { total: 1500, remaining: 1500, running: false, endAt: 0, done: false, lastRing: 0, lastSec: -1 };
    var swState = { running: false, startAt: 0, elapsed: 0 };
    var clockLastText = '';

    function pad2(n) { n = Math.floor(n); return (n < 10 ? '0' : '') + n; }
    function clamp(v, a, b) { return v < a ? a : (v > b ? b : v); }
    function T(str) { return (window.DT && DT.t) ? DT.t(str) : str; }
    function curLocale() {
        if (window.DT && DT.locale) { try { return DT.locale(); } catch (e) {} }
        return 'en-US';
    }
    function fmtTpl(key, vars) {
        var str = T(key);
        for (var k in vars) if (Object.prototype.hasOwnProperty.call(vars, k)) str = str.split('{' + k + '}').join(String(vars[k]));
        return str;
    }
    function capFirst(str) { return str ? str.charAt(0).toLocaleUpperCase(curLocale()) + str.slice(1) : str; }
    function monthTitle(y, m) {
        try { return capFirst(new Intl.DateTimeFormat(curLocale(), { month: 'long', year: 'numeric' }).format(new Date(y, m, 1))); }
        catch (e) { return MONTHS[m] + ' ' + y; }
    }
    function weekNames() {
        try {
            var out = [], f = new Intl.DateTimeFormat(curLocale(), { weekday: 'short' });
            for (var i = 0; i < 7; i++) out.push(f.format(new Date(2024, 0, 1 + i)));
            return out;
        } catch (e) { return WEEK; }
    }
    function round4(v) { return Math.round(v * 10000) / 10000; }
    function ringHtml(id) {
        return '<div class="dtw-ring"><svg viewBox="0 0 80 80" aria-hidden="true">' +
            '<circle class="bg" cx="40" cy="40" r="32"/>' +
            '<circle class="fg" id="' + id + 'Ring" cx="40" cy="40" r="32" stroke-dasharray="' + RING_C.toFixed(2) + '" stroke-dashoffset="0"/>' +
            '</svg><div class="dtw-ring-val" id="' + id + 'Val">--</div></div>';
    }
    function clockTicks() {
        var out = '';
        for (var i = 0; i < 60; i++) {
            var a = i * Math.PI / 30;
            var major = (i % 5 === 0);
            var r1 = major ? 37.5 : 40.5, r2 = 44;
            var x1 = 50 + Math.sin(a) * r1, y1 = 50 - Math.cos(a) * r1;
            var x2 = 50 + Math.sin(a) * r2, y2 = 50 - Math.cos(a) * r2;
            out += '<line class="tick' + (major ? ' major' : '') + '" x1="' + x1.toFixed(2) + '" y1="' + y1.toFixed(2) +
                '" x2="' + x2.toFixed(2) + '" y2="' + y2.toFixed(2) + '"/>';
        }
        return out;
    }

    function ensureBuilt() {
        if (built) return true;
        var l = document.getElementById('widgetsLayer');
        if (!l) return false;
        layer = l;
        layer.dataset.style = 'deep';
        layer.innerHTML = [
            '<div class="widget" data-id="clock" tabindex="0" style="--i:0" role="group" aria-label="Часы">' +
                '<div class="dtw-clock">' +
                    '<div class="dtw-clock-face"><svg viewBox="0 0 100 100" aria-hidden="true">' +
                        '<circle class="dial" cx="50" cy="50" r="46"/>' + clockTicks() +
                        '<line class="hand h" id="dtwHour" x1="50" y1="50" x2="50" y2="27"/>' +
                        '<line class="hand m" id="dtwMin" x1="50" y1="50" x2="50" y2="16"/>' +
                        '<line class="hand s" id="dtwSec" x1="50" y1="55" x2="50" y2="12"/>' +
                        '<circle class="pivot" cx="50" cy="50" r="2.4"/>' +
                    '</svg></div>' +
                    '<div class="dtw-clock-digital" id="dtwClockTime">--:--</div>' +
                '</div>' +
            '</div>',
            '<div class="widget" data-id="calendar" tabindex="0" style="--i:1" role="group" aria-label="Календарь">' +
                '<div class="dtw-cal">' +
                    '<div class="dtw-cal-head"><span class="dtw-cal-title" id="dtwCalTitle"></span>' +
                        '<div class="dtw-cal-nav"><button type="button" data-dtw-nodrag id="dtwCalPrev" aria-label="Предыдущий месяц">‹</button>' +
                        '<button type="button" data-dtw-nodrag id="dtwCalNext" aria-label="Следующий месяц">›</button></div>' +
                    '</div>' +
                    '<div class="dtw-cal-week">' + WEEK.map(function (w) { return '<span>' + w + '</span>'; }).join('') + '</div>' +
                    '<div class="dtw-cal-days" id="dtwCalDays"></div>' +
                '</div>' +
            '</div>',
            '<div class="widget" data-id="quote" tabindex="0" style="--i:2" role="group" aria-label="Цитата">' +
                '<div class="dtw-quote" id="dtwQuote">' +
                    '<div class="dtw-quote-mark">“</div>' +
                    '<blockquote id="dtwQuoteText"></blockquote>' +
                    '<div class="dtw-quote-foot"><span class="dtw-quote-author" id="dtwQuoteAuthor"></span>' +
                    '<button type="button" class="dtw-quote-btn" data-dtw-nodrag id="dtwQuoteNext">Другая</button></div>' +
                '</div>' +
            '</div>',
            '<div class="widget" data-id="day" tabindex="0" style="--i:3" role="group" aria-label="Прогресс дня">' +
                '<div class="dtw-day">' + ringHtml('dtwDay') +
                    '<div class="dtw-day-info"><div class="dtw-cap">Прогресс дня</div>' +
                    '<div class="dtw-day-title" id="dtwDayTitle">—</div>' +
                    '<div class="dtw-day-sub" id="dtwDaySub"></div></div>' +
                '</div>' +
            '</div>',
            '<div class="widget" data-id="focus" tabindex="0" style="--i:4" role="group" aria-label="Таймер фокуса">' +
                '<div class="dtw-focus"><div class="dtw-cap">Фокус · 25 мин</div>' + ringHtml('dtwFocus') +
                    '<div class="dtw-btn-row"><button type="button" class="dtw-btn primary" data-dtw-nodrag id="dtwFocusToggle">Старт</button>' +
                    '<button type="button" class="dtw-btn" data-dtw-nodrag id="dtwFocusReset">Сброс</button></div>' +
                '</div>' +
            '</div>',
            '<div class="widget" data-id="stopwatch" tabindex="0" style="--i:5" role="group" aria-label="Секундомер">' +
                '<div class="dtw-sw"><div class="dtw-cap">Секундомер</div>' +
                    '<div class="dtw-sw-time"><span id="dtwSwMain">00:00</span><small id="dtwSwMs">.00</small></div>' +
                    '<div class="dtw-btn-row"><button type="button" class="dtw-btn primary" data-dtw-nodrag id="dtwSwToggle">Старт</button>' +
                    '<button type="button" class="dtw-btn" data-dtw-nodrag id="dtwSwReset">Сброс</button></div>' +
                '</div>' +
            '</div>',
            '<div class="widget" data-id="note" tabindex="0" style="--i:6" role="group" aria-label="Заметка">' +
                '<div class="dtw-note"><div class="dtw-cap">Заметка</div>' +
                    '<textarea id="dtwNote" class="dtw-note-input" data-dtw-nodrag placeholder="Что нужно не забыть…" spellcheck="false"></textarea>' +
                '</div>' +
            '</div>',
            '<div class="widget" data-id="countdown" tabindex="0" style="--i:7" role="group" aria-label="До Нового года">' +
                '<div class="dtw-count"><div class="dtw-count-num"><span id="dtwCountDays">--</span><small id="dtwCountWord">дней</small></div>' +
                    '<div class="dtw-cap">до Нового года</div></div>' +
            '</div>'
        ].join('');

        IDS.forEach(function (id) {
            var root = layer.querySelector('.widget[data-id="' + id + '"]');
            var map = { root: root };
            root.querySelectorAll('[id]').forEach(function (n) { map[n.id] = n; });
            els[id] = map;
        });
        // Некоторые элементы без id (иконка/текст) достаём по селекторам.
        els.day.ring = els.day.dtwDayRing;
        els.day.val = els.day.dtwDayVal;
        els.focus.ring = els.focus.dtwFocusRing;
        els.focus.val = els.focus.dtwFocusVal;
        els.sw = {
            main: els.stopwatch.dtwSwMain,
            ms: els.stopwatch.dtwSwMs,
            toggle: els.stopwatch.dtwSwToggle,
            reset: els.stopwatch.dtwSwReset
        };
        els.focus.toggle = els.focus.dtwFocusToggle;
        els.focus.reset = els.focus.dtwFocusReset;
        els.cal = { title: els.calendar.dtwCalTitle, days: els.calendar.dtwCalDays, week: els.calendar.root.querySelector('.dtw-cal-week') };
        if (els.focus.toggle) els.focus.toggle.__key = 'Старт';
        if (els.sw.toggle) els.sw.toggle.__key = 'Старт';
        els.quote.box = els.quote.dtwQuote;
        els.quote.text = els.quote.dtwQuoteText;
        els.quote.author = els.quote.dtwQuoteAuthor;

        built = true;
        current.enabled = true;
        bindUi();
        applyPositions();
        // После вступительной анимации снимаем её с виджетов, чтобы перетаскивание
        // и возврат к обычному состоянию не перезапускали dtwIn (без мигания).
        IDS.forEach(function (id, i) {
            (function (el, delay) {
                setTimeout(function () { if (el) el.classList.add('dtw-ready'); }, delay + 700);
            })(els[id].root, 80 + i * 55);
        });

        calView = new Date();
        calView.setDate(1);
        renderCalendar();
        updateDayProgress();
        updateCountdown();
        renderQuote(false);
        loadNote();
        updateFocusUi(true);
        updateClock(true);
        renderCalendar();
        applyWidgetLanguage();
        startLoop();
        return true;
    }

    function bindUi() {
        layer.addEventListener('pointerdown', onPointerDown);
        window.addEventListener('pointermove', onPointerMove, { passive: false });
        window.addEventListener('pointerup', endDrag);
        window.addEventListener('pointercancel', endDrag);
        layer.addEventListener('keydown', onLayerKeyDown);
        window.addEventListener('resize', function () {
            clearTimeout(resizeTimer);
            resizeTimer = setTimeout(function () { if (built && !dragging) applyPositions(); }, 80);
        });

        els.calendar.dtwCalPrev.addEventListener('click', function () {
            calView.setMonth(calView.getMonth() - 1);
            renderCalendar();
        });
        els.calendar.dtwCalNext.addEventListener('click', function () {
            calView.setMonth(calView.getMonth() + 1);
            renderCalendar();
        });
        els.quote.dtwQuoteNext.addEventListener('click', function () {
            quoteIdx = (quoteIdx + 1) % QUOTES.length;
            quoteLast = Date.now();
            renderQuote(true);
        });
        els.focus.toggle.addEventListener('click', toggleFocus);
        els.focus.reset.addEventListener('click', resetFocus);
        els.sw.toggle.addEventListener('click', toggleStopwatch);
        els.sw.reset.addEventListener('click', resetStopwatch);
        els.note.dtwNote.addEventListener('input', function () {
            clearTimeout(noteSaveTimer);
            noteSaveTimer = setTimeout(function () {
                try { localStorage.setItem('deeptiz.widget.note', els.note.dtwNote.value); } catch (e) {}
            }, 300);
        });
    }

    /* ----------------------------- геометрия и drag ---------------------------- */

    function defaultPos(id, W, H) {
        var el = els[id].root;
        var w = el.offsetWidth, h = el.offsetHeight;
        var m = 22;
        if (id === 'clock') return [m, 20];
        if (id === 'calendar') return [W - w - m, 20];
        if (id === 'quote') return [(W - w) / 2, 20];
        if (id === 'day') return [m, 20 + els.clock.root.offsetHeight + 16];
        if (id === 'focus') return [W - w - m, 20 + els.calendar.root.offsetHeight + 16];
        if (id === 'stopwatch') return [m, H - h - 28];
        if (id === 'note') return [W - w - m, H - h - 28];
        if (id === 'countdown') return [(W - w) / 2, H - h - 26];
        return [m, m];
    }

    function applyPositions() {
        if (!built) return;
        var W = window.innerWidth, H = window.innerHeight;
        IDS.forEach(function (id) {
            if (hiddenIds[id]) return;
            var el = els[id].root;
            var w = el.offsetWidth, h = el.offsetHeight;
            if (w <= 0 || h <= 0) w = el.offsetWidth, h = el.offsetHeight;
            var x, y;
            var saved = customLayout && layout && Array.isArray(layout[id]) ? layout[id] : null;
            if (saved && saved.length >= 2 && isFinite(Number(saved[0])) && isFinite(Number(saved[1]))) {
                x = Number(saved[0]) * Math.max(0, W - w);
                y = Number(saved[1]) * Math.max(0, H - h);
            } else {
                var p = defaultPos(id, W, H);
                x = p[0]; y = p[1];
            }
            x = clamp(x, 0, Math.max(0, W - w));
            y = clamp(y, 0, Math.max(0, H - h));
            el.style.left = Math.round(x) + 'px';
            el.style.top = Math.round(y) + 'px';
        });
    }

    function saveLayout() {
        if (!built) return;
        var W = window.innerWidth, H = window.innerHeight;
        var obj = {};
        IDS.forEach(function (id) {
            if (hiddenIds[id]) {
                if (layout && Array.isArray(layout[id])) obj[id] = layout[id];
                return;
            }
            var el = els[id].root;
            var w = el.offsetWidth, h = el.offsetHeight;
            var x = parseFloat(el.style.left) || 0;
            var y = parseFloat(el.style.top) || 0;
            obj[id] = [
                W - w > 1 ? round4(clamp(x / (W - w), 0, 1)) : 0,
                H - h > 1 ? round4(clamp(y / (H - h), 0, 1)) : 0
            ];
        });
        var json = JSON.stringify(obj);
        layout = obj;
        customLayout = true;
        ownLayout = json;
        lastLayoutStr = json;
        if (window.deep && typeof deep.setSetting === 'function') {
            try {
                var p = deep.setSetting('newTabWidgetsLayout', json);
                if (p && p.catch) p.catch(function () {});
            } catch (e) {}
        }
    }

    function scheduleSave() {
        clearTimeout(saveTimer);
        saveTimer = setTimeout(saveLayout, 260);
    }

    function protectedRect() {
        var sels = ['.nt-brand', '#searchForm', '#quickLinks'];
        var L = Infinity, T = Infinity, R = -Infinity, B = -Infinity, any = false;
        for (var i = 0; i < sels.length; ++i) {
            var n = document.querySelector(sels[i]);
            if (!n) continue;
            var r = n.getBoundingClientRect();
            if (r.width < 2 || r.height < 2) continue;
            any = true;
            if (r.left < L) L = r.left;
            if (r.top < T) T = r.top;
            if (r.right > R) R = r.right;
            if (r.bottom > B) B = r.bottom;
        }
        if (!any) return null;
        var pad = 16;
        return { left: L - pad, top: T - pad, right: R + pad, bottom: B + pad, id: 'content' };
    }

    function obstaclesFor(id) {
        var obs = [];
        var pr = protectedRect();
        if (pr) obs.push(pr);
        IDS.forEach(function (other) {
            if (other === id || hiddenIds[other] || !current.enabled) return;
            var el = els[other].root;
            if (!el || el.classList.contains('dtw-hidden')) return;
            var x = parseFloat(el.style.left) || 0;
            var y = parseFloat(el.style.top) || 0;
            var w = el.offsetWidth, h = el.offsetHeight;
            if (w <= 0 || h <= 0) return;
            obs.push({
                left: x - COLLISION_GAP, top: y - COLLISION_GAP,
                right: x + w + COLLISION_GAP, bottom: y + h + COLLISION_GAP,
                id: other
            });
        });
        return obs;
    }

    function collidesAny(x, y, w, h, obs) {
        for (var i = 0; i < obs.length; ++i) {
            var o = obs[i];
            if (x < o.right - 0.5 && x + w > o.left + 0.5 && y < o.bottom - 0.5 && y + h > o.top + 0.5) return o;
        }
        return null;
    }

    function tryMoveWidget(id, x, y, obs, prevX, prevY) {
        var el = els[id].root;
        var w = el.offsetWidth, h = el.offsetHeight;
        if (!collidesAny(x, y, w, h, obs)) return { x: x, y: y, hit: false };
        if (x !== prevX || y !== prevY) {
            if (x !== prevX && !collidesAny(x, prevY, w, h, obs)) return { x: x, y: prevY, hit: true };
            if (y !== prevY && !collidesAny(prevX, y, w, h, obs)) return { x: prevX, y: y, hit: true };
        }
        return { x: prevX, y: prevY, hit: true };
    }

    function bumpWidget(el) {
        if (!el) return;
        var now = Date.now();
        if (now - (el.__dtwBumpAt || 0) < 130) return;
        el.__dtwBumpAt = now;
        el.classList.remove('dtw-bump');
        void el.offsetWidth;
        el.classList.add('dtw-bump');
        clearTimeout(el.__dtwBumpTimer);
        el.__dtwBumpTimer = setTimeout(function () { el.classList.remove('dtw-bump'); }, 270);
    }

    function onPointerDown(e) {
        if (!current.enabled) return;
        if (e.pointerType === 'mouse' && e.button !== 0) return;
        var t = e.target;
        if (!t || !t.closest) return;
        if (t.closest('button, textarea, input, select, a, [data-dtw-nodrag]')) return;
        var widget = t.closest('.widget');
        if (!widget) return;
        e.preventDefault();
        var rect = widget.getBoundingClientRect();
        var left = parseFloat(widget.style.left);
        var top = parseFloat(widget.style.top);
        if (!isFinite(left)) left = rect.left;
        if (!isFinite(top)) top = rect.top;
        dragging = {
            widget: widget,
            id: widget.dataset.id,
            pointerId: e.pointerId,
            startX: e.clientX,
            startY: e.clientY,
            left: left,
            top: top,
            curX: left,
            curY: top,
            moved: false,
            obs: obstaclesFor(widget.dataset.id)
        };
        widget.classList.add('dragging', 'dtw-ready');
        try { widget.setPointerCapture(e.pointerId); } catch (err) {}
    }

    function applyDragPosition(d) {
        var el = d.widget;
        el.style.left = Math.round(d.curX) + 'px';
        el.style.top = Math.round(d.curY) + 'px';
    }

    function onPointerMove(e) {
        if (!dragging || e.pointerId !== dragging.pointerId) return;
        var dx = e.clientX - dragging.startX;
        var dy = e.clientY - dragging.startY;
        if (Math.abs(dx) + Math.abs(dy) > 2) dragging.moved = true;
        var el = dragging.widget;
        var W = window.innerWidth, H = window.innerHeight;
        var w = el.offsetWidth, h = el.offsetHeight;
        var x = clamp(dragging.left + dx, 0, Math.max(0, W - w));
        var y = clamp(dragging.top + dy, 0, Math.max(0, H - h));
        var res = tryMoveWidget(dragging.id, x, y, dragging.obs, dragging.curX, dragging.curY);
        dragging.curX = res.x;
        dragging.curY = res.y;
        applyDragPosition(dragging);
        if (res.hit) bumpWidget(el);
        if (e.cancelable) e.preventDefault();
    }

    function endDrag(e) {
        if (!dragging) return;
        if (e && e.pointerId !== undefined && e.pointerId !== dragging.pointerId) return;
        var d = dragging;
        dragging = null;
        d.widget.classList.remove('dragging', 'dtw-bump');
        d.widget.classList.add('dtw-ready');
        try { d.widget.releasePointerCapture(d.pointerId); } catch (err) {}
        if (d.moved) {
            customLayout = true;
            saveLayout();
        }
    }

    function onLayerKeyDown(e) {
        if (!current.enabled) return;
        var t = e.target;
        if (t && t.closest && t.closest('button, textarea, input, select')) return;
        var widget = t && t.closest ? t.closest('.widget') : null;
        if (!widget) return;
        var step = e.shiftKey ? 40 : 12;
        var dx = 0, dy = 0;
        if (e.key === 'ArrowLeft') dx = -step;
        else if (e.key === 'ArrowRight') dx = step;
        else if (e.key === 'ArrowUp') dy = -step;
        else if (e.key === 'ArrowDown') dy = step;
        else return;
        e.preventDefault();
        var W = window.innerWidth, H = window.innerHeight;
        var w = widget.offsetWidth, h = widget.offsetHeight;
        var prevX = parseFloat(widget.style.left) || 0;
        var prevY = parseFloat(widget.style.top) || 0;
        var x = clamp(prevX + dx, 0, Math.max(0, W - w));
        var y = clamp(prevY + dy, 0, Math.max(0, H - h));
        var id = widget.dataset.id;
        var res = tryMoveWidget(id, x, y, obstaclesFor(id), prevX, prevY);
        if (res.hit && (res.x === prevX && res.y === prevY)) bumpWidget(widget);
        widget.style.left = Math.round(res.x) + 'px';
        widget.style.top = Math.round(res.y) + 'px';
        widget.classList.add('dtw-ready');
        customLayout = true;
        scheduleSave();
    }

    /* --------------------------------- Часы ---------------------------------- */

    function updateClock(force) {
        if (!built) return;
        var now = new Date();
        var sec = now.getSeconds() + now.getMilliseconds() / 1000;
        var min = now.getMinutes() + sec / 60;
        var hr = (now.getHours() % 12) + min / 60;
        els.clock.dtwHour.setAttribute('transform', 'rotate(' + (hr * 30).toFixed(2) + ' 50 50)');
        els.clock.dtwMin.setAttribute('transform', 'rotate(' + (min * 6).toFixed(2) + ' 50 50)');
        els.clock.dtwSec.setAttribute('transform', 'rotate(' + (sec * 6).toFixed(2) + ' 50 50)');
        var txt = pad2(now.getHours()) + ':' + pad2(now.getMinutes());
        if (force || txt !== clockLastText) {
            clockLastText = txt;
            els.clock.dtwClockTime.textContent = txt;
        }
    }

    /* ------------------------------- Календарь ------------------------------- */

    function renderCalendar() {
        if (!calView) return;
        var y = calView.getFullYear(), m = calView.getMonth();
        els.calendar.dtwCalTitle.textContent = monthTitle(y, m);
        if (els.cal.week) els.cal.week.innerHTML = weekNames().map(function (w) { return '<span>' + w + '</span>'; }).join('');
        var first = new Date(y, m, 1);
        var offset = (first.getDay() + 6) % 7;
        var daysInMonth = new Date(y, m + 1, 0).getDate();
        var total = Math.ceil((offset + daysInMonth) / 7) * 7;
        var today = new Date();
        var html = '';
        for (var i = 0; i < total; i++) {
            var dayNum = i - offset + 1;
            var d = new Date(y, m, dayNum);
            var isOther = dayNum < 1 || dayNum > daysInMonth;
            var isToday = d.getFullYear() === today.getFullYear() && d.getMonth() === today.getMonth() && d.getDate() === today.getDate();
            html += '<span class="' + (isOther ? 'other' : '') + (isToday ? ' today' : '') + '">' + d.getDate() + '</span>';
        }
        els.cal.days.innerHTML = html;
    }

    /* -------------------------------- Прогресс ------------------------------- */

    function updateDayProgress() {
        if (!built) return;
        var now = new Date();
        var sec = now.getHours() * 3600 + now.getMinutes() * 60 + now.getSeconds() + now.getMilliseconds() / 1000;
        var p = clamp(sec / 86400, 0, 1);
        els.day.ring.style.strokeDashoffset = String(RING_C * (1 - p));
        var pctInt = Math.round(p * 100);
        els.day.val.textContent = pctInt + '%';
        els.day.dtwDayTitle.textContent = fmtTpl('Прошло {p}%', { p: pctInt });
        var left = Math.max(0, 86400 - sec);
        var hrs = Math.floor(left / 3600), mins = Math.floor((left % 3600) / 60);
        els.day.dtwDaySub.textContent = fmtTpl('До конца дня {h} ч {m} м', { h: hrs, m: mins });
    }

    function updateCountdown() {
        if (!built) return;
        var now = new Date();
        var target = new Date(now.getFullYear() + 1, 0, 1, 0, 0, 0);
        var diff = Math.max(0, target.getTime() - now.getTime());
        var days = Math.ceil(diff / 86400000);
        els.countdown.dtwCountDays.textContent = String(days);
        var n10 = days % 10, n100 = days % 100;
        var word = (n10 === 1 && n100 !== 11) ? 'день' : ((n10 >= 2 && n10 <= 4 && (n100 < 12 || n100 > 14)) ? 'дня' : 'дней');
        els.countdown.dtwCountWord.textContent = T(word);
    }

    /* --------------------------------- Цитаты -------------------------------- */

    function renderQuote(animate) {
        if (!built) return;
        quoteIdx = ((quoteIdx % QUOTES.length) + QUOTES.length) % QUOTES.length;
        var q = QUOTES[quoteIdx];
        var box = els.quote.box;
        box.classList.remove('swap');
        els.quote.text.textContent = T(q.text);
        els.quote.author.textContent = '— ' + T(q.author);
        if (animate) {
            void box.offsetWidth;
            box.classList.add('swap');
        }
    }

    /* ------------------------------ Фокус-таймер ------------------------------ */

    function setFocusToggle(key) {
        els.focus.toggle.__key = key;
        els.focus.toggle.textContent = T(key);
    }
    function setSwToggle(key) {
        els.sw.toggle.__key = key;
        els.sw.toggle.textContent = T(key);
    }

    function updateFocusUi(force) {
        if (!built) return;
        var remaining = focusState.remaining;
        if (focusState.running) remaining = Math.max(0, (focusState.endAt - Date.now()) / 1000);
        if (focusState.running && remaining <= 0) {
            focusState.running = false;
            focusState.remaining = 0;
            focusState.done = true;
            setFocusToggle('Ещё раз');
        }
        if (focusState.done) {
            els.focus.val.textContent = T('Готово');
            els.focus.ring.style.strokeDashoffset = String(RING_C);
            return;
        }
        var totalShown = Math.ceil(remaining - 1e-6);
        if (force || totalShown !== focusState.lastSec) {
            focusState.lastSec = totalShown;
            els.focus.val.textContent = pad2(Math.floor(totalShown / 60)) + ':' + pad2(totalShown % 60);
        }
        var now = Date.now();
        if (force || now - focusState.lastRing > 180) {
            focusState.lastRing = now;
            var frac = clamp(remaining / focusState.total, 0, 1);
            els.focus.ring.style.strokeDashoffset = String(RING_C * (1 - frac));
        }
    }

    function toggleFocus() {
        if (focusState.done) { resetFocus(); focusState.running = true; focusState.endAt = Date.now() + focusState.remaining * 1000; setFocusToggle('Пауза'); focusState.lastRing = 0; return; }
        if (focusState.running) {
            focusState.remaining = Math.max(0, (focusState.endAt - Date.now()) / 1000);
            focusState.running = false;
            setFocusToggle('Продолжить');
        } else {
            focusState.running = true;
            focusState.endAt = Date.now() + focusState.remaining * 1000;
            setFocusToggle('Пауза');
        }
        focusState.lastRing = 0;
        focusState.lastSec = -1;
        updateFocusUi(true);
    }

    function resetFocus() {
        focusState.running = false;
        focusState.done = false;
        focusState.remaining = focusState.total;
        focusState.endAt = 0;
        focusState.lastRing = 0;
        focusState.lastSec = -1;
        setFocusToggle('Старт');
        updateFocusUi(true);
    }

    /* ------------------------------- Секундомер ------------------------------- */

    function updateStopwatch() {
        if (!built) return;
        var ms = swState.elapsed + (swState.running ? Date.now() - swState.startAt : 0);
        var totalCs = Math.floor(ms / 10);
        var cs = totalCs % 100;
        var totalSec = Math.floor(totalCs / 100);
        var s = totalSec % 60;
        var m = Math.floor(totalSec / 60);
        els.sw.main.textContent = pad2(m) + ':' + pad2(s);
        els.sw.ms.textContent = '.' + pad2(cs);
    }

    function toggleStopwatch() {
        if (swState.running) {
            swState.elapsed += Date.now() - swState.startAt;
            swState.running = false;
            setSwToggle('Старт');
        } else {
            swState.startAt = Date.now();
            swState.running = true;
            setSwToggle('Пауза');
        }
        updateStopwatch();
    }

    function resetStopwatch() {
        swState.running = false;
        swState.elapsed = 0;
        setSwToggle('Старт');
        updateStopwatch();
    }

    /* --------------------------------- Заметка -------------------------------- */

    function loadNote() {
        try {
            var v = localStorage.getItem('deeptiz.widget.note');
            if (v) els.note.dtwNote.value = v;
        } catch (e) {}
    }

    /* ------------------------------- Главный цикл ----------------------------- */

    function frame() {
        rafId = 0;
        if (!built || !current.enabled) return;
        if (!document.hidden) {
            var now = Date.now();
            updateClock(false);
            if (swState.running) updateStopwatch();
            if (focusState.running) updateFocusUi(false);
            if (now - dayLast > 30000) { dayLast = now; updateDayProgress(); updateCountdown(); }
            if (now - quoteLast > 32000) {
                quoteLast = now;
                quoteIdx = (quoteIdx + 1) % QUOTES.length;
                renderQuote(true);
            }
        }
        rafId = requestAnimationFrame(frame);
    }

    function startLoop() {
        if (!rafId) rafId = requestAnimationFrame(frame);
    }
    function stopLoop() {
        if (rafId) { cancelAnimationFrame(rafId); rafId = 0; }
    }

    /* ------------------------------ Локализация ------------------------------ */

    function applyWidgetLanguage() {
        if (!built) return;
        var labels = {
            clock: 'Часы', calendar: 'Календарь', quote: 'Цитата', day: 'Прогресс дня',
            focus: 'Таймер фокуса', stopwatch: 'Секундомер', note: 'Заметка', countdown: 'До Нового года'
        };
        IDS.forEach(function (id) {
            if (els[id] && els[id].root && labels[id]) els[id].root.setAttribute('aria-label', T(labels[id]));
        });
        function setCap(id, key) {
            var cap = els[id].root.querySelector('.dtw-cap');
            if (cap) cap.textContent = T(key);
        }
        setCap('focus', 'Фокус · 25 мин');
        setCap('day', 'Прогресс дня');
        setCap('stopwatch', 'Секундомер');
        setCap('note', 'Заметка');
        setCap('countdown', 'до Нового года');
        if (els.calendar.dtwCalPrev) els.calendar.dtwCalPrev.setAttribute('aria-label', T('Предыдущий месяц'));
        if (els.calendar.dtwCalNext) els.calendar.dtwCalNext.setAttribute('aria-label', T('Следующий месяц'));
        if (els.quote.dtwQuoteNext) els.quote.dtwQuoteNext.textContent = T('Другая');
        if (els.focus.reset) els.focus.reset.textContent = T('Сброс');
        if (els.sw.reset) els.sw.reset.textContent = T('Сброс');
        if (els.focus.toggle.__key) els.focus.toggle.textContent = T(els.focus.toggle.__key);
        if (els.sw.toggle.__key) els.sw.toggle.textContent = T(els.sw.toggle.__key);
        if (els.note.dtwNote) els.note.dtwNote.setAttribute('placeholder', T('Что нужно не забыть…'));
        renderCalendar();
        updateDayProgress();
        updateCountdown();
        renderQuote(false);
        updateFocusUi(true);
        updateStopwatch();
    }

    /* ------------------------------- Конфигурация ----------------------------- */

    function applyConfig(s, ui) {
        if (!s) return;
        var style = s.newTabWidgetStyle || 'deep';
        if (['deep', 'apple', 'minimal', 'minimalny'].indexOf(style) < 0) style = 'deep';
        if (layer.dataset.style !== style) layer.dataset.style = style;
        var enabled = s.newTabWidgetsEnabled !== false;
        layer.classList.toggle('dtw-off', !enabled);
        var noAnim = !ui || !ui.theme || ui.theme.animations === false ||
            !!(window.matchMedia && window.matchMedia('(prefers-reduced-motion: reduce)').matches);
        layer.classList.toggle('no-anim', noAnim);
        var rawHidden = s.newTabWidgetsHidden;
        if (!Array.isArray(rawHidden) && typeof rawHidden === 'string') {
            try { rawHidden = JSON.parse(rawHidden); } catch (e) { rawHidden = []; }
        }
        if (!Array.isArray(rawHidden)) rawHidden = [];
        var sig = rawHidden.join(',');
        if (sig !== hiddenSig) {
            hiddenSig = sig;
            hiddenIds = {};
            rawHidden.forEach(function (id) { if (IDS.indexOf(id) >= 0) hiddenIds[id] = true; });
            IDS.forEach(function (id) {
                var el = els[id].root;
                var off = !!hiddenIds[id];
                el.classList.toggle('dtw-hidden', off);
                if (!off) {
                    el.classList.add('dtw-ready');
                    el.classList.remove('dragging', 'dtw-bump');
                }
            });
            if (!dragging) applyPositions();
        }
        if (enabled !== current.enabled) {
            current.enabled = enabled;
            if (enabled) startLoop(); else stopLoop();
        }
        var layoutStr = s.newTabWidgetsLayout || '';
        if (layoutStr !== lastLayoutStr) {
            lastLayoutStr = layoutStr;
            if (layoutStr && layoutStr !== ownLayout) {
                try {
                    var parsed = JSON.parse(layoutStr);
                    if (parsed && typeof parsed === 'object' && !Array.isArray(parsed)) {
                        layout = parsed;
                        customLayout = true;
                    } else {
                        layout = {};
                        customLayout = false;
                    }
                } catch (e) {
                    layout = {};
                    customLayout = false;
                }
            } else if (!layoutStr) {
                layout = {};
                customLayout = false;
                ownLayout = '';
            }
        }
        if (!dragging) applyPositions();
    }

    function configure(s, ui) {
        pendingCfg = { s: s, ui: ui };
        if (!ensureBuilt()) return;
        applyConfig(s, ui);
    }

    if (document.readyState === 'loading') {
        document.addEventListener('DOMContentLoaded', function () {
            ensureBuilt();
            if (pendingCfg && pendingCfg.s) applyConfig(pendingCfg.s, pendingCfg.ui);
        }, { once: true });
    } else {
        ensureBuilt();
    }

    window.addEventListener('dt-language', function () {
        if (built) applyWidgetLanguage();
    });

    window.DTWidgets = {
        configure: configure,
        applyPositions: function () { if (!dragging) applyPositions(); },
        getLayout: function () { return ownLayout || lastLayoutStr || ''; }
    };
})();
