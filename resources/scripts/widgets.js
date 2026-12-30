/* DeepTiz Browser — перетаскиваемые виджеты новой вкладки */
(function () {
    'use strict';
    if (window.__dtWidgetsLoaded) return;
    window.__dtWidgetsLoaded = true;
    if (window.top !== window.self) return;

    var IDS = ['clock', 'calendar', 'quote', 'day', 'focus', 'stopwatch', 'note', 'countdown', 'ai'];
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
    // Default CSS sizes remain untouched until a user explicitly resizes a widget.
    var BASE_SIZE = { clock:[190,190], calendar:[212,204], quote:[292,118], day:[200,126],
        focus:[206,178], stopwatch:[206,148], note:[252,164], countdown:[206,110], ai:[304,176] };
    var FLEX_MIN = { quote:[200,120], note:[170,110], ai:[265,170] };
    var COLLISION_GAP = 6;
    var dragging = null;
    var saveTimer = null;
    var layoutRaf = 0;
    var layoutPending = false;
    var layoutObserver = null;
    var pendingSaveIds = {};
    var aiGeometryTimer = null;
    var aiInputFontKey = '';
    var compactShelf = false;
    var shelfViewport = [0,0];
    var rafId = 0;
    var quoteIdx = 0;
    var quoteLast = 0;
    var dayLast = 0;
    var calView = null;
    var noteSaveTimer = null;
    var focusState = { total: 1500, remaining: 1500, running: false, endAt: 0, done: false, lastRing: 0, lastSec: -1 };
    var swState = { running: false, startAt: 0, elapsed: 0 };
    var clockLastText = '';
    var aiBound = false;
    var aiBusy = false;
    var aiReq = '';
    var aiStateKey = 'Готов';
    var aiTypingEnabled = true;
    var aiTypingStyle = 'rise';
    var aiTargetText = '';
    var aiRenderedText = '';
    var aiStreamRaf = 0;
    var aiRevealAccum = 0;
    var aiLastFrameTs = 0;
    var aiFinalPending = false;
    var aiWaitingPlaceholder = false;
    var aiWordEl = null;
    var aiExpanded = false;
    var aiScrollRaf = 0;
    var aiScrollTarget = 0;
    var aiScrollLastTs = 0;
    var aiScrollActive = false;
    var aiScrollPos = 0;
    var aiScrollFast = false;
    var aiCodeMode = false;
    var aiCopyText = '';
    var aiPendingReady = null;
    var aiPendingUpdate = null;
    var aiAttachmentInfo = null;
    var aiAttachBusy = false;
    var aiGraphemeSegmenter = null;
    try {
        if (typeof Intl !== 'undefined' && Intl.Segmenter) {
            aiGraphemeSegmenter = new Intl.Segmenter(undefined, { granularity: 'grapheme' });
        }
    } catch (e) {}
    function aiGraphemes(str) {
        if (!str) return [];
        if (aiGraphemeSegmenter) {
            var out = [];
            var segs = aiGraphemeSegmenter.segment(str);
            var it = segs[Symbol.iterator]();
            for (var part = it.next(); !part.done; part = it.next()) out.push(part.value.segment);
            return out;
        }
        return Array.from(str);
    }
    var aiTargetGraphemes = [];
    var aiRenderedGraphemeCount = 0;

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
            '</div>',
            '<div class="widget" data-id="ai" tabindex="0" style="--i:8" role="group" aria-label="DeepTiz AI">' +
                '<div class="dtw-ai">' +
                    '<div class="dtw-ai-head"><div class="dtw-ai-brand">DeepTiz AI</div>' +
                        '<div class="dtw-ai-head-right"><div class="dtw-ai-state" id="dtwAiState">Готов</div>' +
                            '<button type="button" class="dtw-ai-copy" id="dtwAiCopy" data-dtw-nodrag disabled aria-label="Скопировать текст" title="Скопировать текст">' +
                                '<svg viewBox="0 0 24 24" aria-hidden="true"><rect x="9" y="9" width="11" height="11" rx="2" fill="none" stroke="currentColor" stroke-width="1.8"/><path d="M5 15V6a2 2 0 0 1 2-2h9" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round"/></svg>' +
                                '<span class="dtw-ai-copy-label">Скопировать текст</span>' +
                            '</button>' +
                            '<button type="button" class="dtw-ai-expand" id="dtwAiExpand" data-dtw-nodrag aria-label="Развернуть ответ" title="Развернуть">' +
                                '<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M14 4h6v6M20 4l-7 7M10 20H4v-6M4 20l7-7" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"/></svg>' +
                            '</button></div></div>' +
                    '<div class="dtw-ai-answer dtw-ai-idle" id="dtwAiAnswer" data-dtw-nodrag tabindex="0" aria-live="polite">Спросите что угодно…</div>' +
                    '<div class="dtw-ai-attachment" id="dtwAiAttachChip" hidden>' +
                    '<img id="dtwAiAttachThumb" class="dtw-ai-attach-thumb" alt="" hidden>' +
                    '<span id="dtwAiAttachExt" class="dtw-ai-attach-ext" hidden>FILE</span>' +
                    '<div class="dtw-ai-attach-meta"><div id="dtwAiAttachName" class="dtw-ai-attach-name"></div><div id="dtwAiAttachSize" class="dtw-ai-attach-size"></div></div>' +
                    '<button type="button" id="dtwAiAttachRemove" class="dtw-ai-attach-remove" aria-label="Убрать вложение" title="Убрать вложение">×</button>' +
                    '</div>' +
                    '<form class="dtw-ai-form" id="dtwAiForm" data-dtw-nodrag autocomplete="off">' +
                        '<button type="button" id="dtwAiAttach" class="dtw-ai-attach" aria-label="Прикрепить файл" title="Прикрепить файл (или вставьте/перетащите)">' + '<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M21.4 11.6l-8.5 8.5a5 5 0 0 1-7.1-7.1l9.2-9.2a3.4 3.4 0 0 1 4.8 4.8l-9.2 9.2a1.8 1.8 0 0 1-2.5-2.5l8.1-8.1" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round"/></svg>' + '</button>' +
                        '<input type="text" id="dtwAiInput" class="dtw-ai-input" maxlength="500" placeholder="Спросите что угодно…" spellcheck="false">' +
                        '<button type="submit" id="dtwAiSend" class="dtw-ai-send" aria-label="Спросить">' +
                            '<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M5 12h13M13 6l6 6-6 6" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"/></svg>' +
                        '</button>' +
                    '</form>' +
                '</div>' +
            '</div>'
        ].join('');

        IDS.forEach(function (id) {
            var root = layer.querySelector('.widget[data-id="' + id + '"]');
            var map = { root: root };
            root.querySelectorAll('[id]').forEach(function (n) { map[n.id] = n; });
            els[id] = map;
            ['nw','ne','sw','se'].forEach(function (corner) {
                var grip = document.createElement('button');
                grip.type = 'button';
                grip.className = 'dtw-resize-grip dtw-resize-' + corner;
                grip.dataset.corner = corner;
                grip.setAttribute('data-dtw-nodrag', '');
                grip.tabIndex = corner === 'se' ? 0 : -1;
                root.appendChild(grip);
            });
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
        window.addEventListener('resize', function () { schedulePositions(true); });
        if (typeof ResizeObserver !== 'undefined') {
            layoutObserver = new ResizeObserver(function (entries) {
                // The explicit AI expand/collapse changes its box every frame;
                // do not interrupt that intentional animation or reflow siblings.
                if (entries.some(function (entry) {
                    return entry.target !== els.ai.root ||
                        (!aiExpanded && !els.ai.root.classList.contains('dtw-ai-geometry-transition'));
                })) schedulePositions(false);
            });
            IDS.forEach(function (id) { layoutObserver.observe(els[id].root); });
            ['.nt-brand','#searchForm','#quickLinks'].forEach(function (sel) {
                var el = document.querySelector(sel); if (el) layoutObserver.observe(el);
            });
        }
        if (document.fonts && document.fonts.ready) {
            document.fonts.ready.then(function () { syncAiInputMetrics(true); schedulePositions(false); });
            if (document.fonts.addEventListener) document.fonts.addEventListener('loadingdone',function () { syncAiInputMetrics(true); });
        }
        syncAiInputMetrics(false);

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
        if (els.ai.dtwAiForm) {
            els.ai.dtwAiForm.addEventListener('submit', function (e) {
                e.preventDefault();
                submitAi();
            });
        }
        var aiAttachBtn = document.getElementById('dtwAiAttach');
        if (aiAttachBtn) {
            aiAttachBtn.addEventListener('click', function (e) {
                e.preventDefault();
                pickAiAttachmentUi();
            });
        }
        var aiAttachRemoveBtn = document.getElementById('dtwAiAttachRemove');
        if (aiAttachRemoveBtn) {
            aiAttachRemoveBtn.addEventListener('click', function (e) {
                e.preventDefault();
                if (aiBusy || aiAttachBusy) return;
                clearAiAttachmentUi(true);
            });
        }
        if (els.ai && els.ai.root) {
            var aiDropBox = els.ai.root.querySelector('.dtw-ai') || els.ai.root;
            var aiDropClear = function () { if (aiDropBox) aiDropBox.classList.remove('dtw-ai-dropping'); };
            var aiDropHasFile = function (dt) {
                if (!dt) return false;
                if (dt.files && dt.files.length) return true;
                if (dt.items) {
                    for (var i = 0; i < dt.items.length; i++) {
                        if (dt.items[i].kind === 'file') return true;
                    }
                }
                return false;
            };
            var aiTakeFile = function (dt) {
                if (!dt) return null;
                if (dt.files && dt.files.length) return dt.files[0];
                if (dt.items) {
                    for (var i = 0; i < dt.items.length; i++) {
                        if (dt.items[i].kind === 'file') {
                            var f = dt.items[i].getAsFile();
                            if (f) return f;
                        }
                    }
                }
                return null;
            };
            els.ai.root.addEventListener('paste', function (e) {
                if (aiBusy || aiAttachBusy) return;
                if (!e.clipboardData) return;
                var f = aiTakeFile(e.clipboardData);
                if (!f) return;
                e.preventDefault();
                readAiFileAttachment(f, true);
            });
            ['dragenter', 'dragover'].forEach(function (evName) {
                els.ai.root.addEventListener(evName, function (e) {
                    if (aiBusy || aiAttachBusy) return;
                    if (!aiDropHasFile(e.dataTransfer)) return;
                    e.preventDefault();
                    if (e.dataTransfer) e.dataTransfer.dropEffect = 'copy';
                    if (aiDropBox) aiDropBox.classList.add('dtw-ai-dropping');
                });
            });
            els.ai.root.addEventListener('dragleave', function (e) {
                if (!aiDropBox) return;
                if (e.relatedTarget && els.ai.root.contains(e.relatedTarget)) return;
                aiDropClear();
            });
            els.ai.root.addEventListener('drop', function (e) {
                if (!aiDropHasFile(e.dataTransfer)) return;
                e.preventDefault();
                aiDropClear();
                if (aiBusy || aiAttachBusy) return;
                var f = aiTakeFile(e.dataTransfer);
                if (f) readAiFileAttachment(f, false);
            });
        }
        if (els.ai.dtwAiExpand) {
            els.ai.dtwAiExpand.addEventListener('click', function (e) {
                e.preventDefault();
                e.stopPropagation();
                toggleAiExpanded();
            });
        }
        if (els.ai.dtwAiCopy) {
            els.ai.dtwAiCopy.addEventListener('click', function (e) {
                e.preventDefault();
                e.stopPropagation();
                copyAiAnswer();
            });
        }
        if (els.ai.dtwAiAnswer) {
            els.ai.dtwAiAnswer.addEventListener('wheel', aiWheel, { passive: false });
        }
        document.addEventListener('keydown', function (e) {
            if (e.key === 'Escape' && aiExpanded) {
                e.preventDefault();
                e.stopPropagation();
                toggleAiExpanded(false);
            }
        }, true);
    }

    function setAiState(key) {
        aiStateKey = key;
        if (els.ai && els.ai.dtwAiState) els.ai.dtwAiState.textContent = T(key);
    }

    function setAiBusy(on) {
        aiBusy = !!on;
        if (els.ai && els.ai.root) els.ai.root.classList.toggle('dtw-ai-busy', aiBusy);
        if (els.ai && els.ai.dtwAiInput) els.ai.dtwAiInput.disabled = aiBusy;
        if (els.ai && els.ai.dtwAiSend) els.ai.dtwAiSend.disabled = aiBusy;
        var attachBtn = document.getElementById('dtwAiAttach');
        if (attachBtn) attachBtn.disabled = aiBusy || aiAttachBusy;
        var rmBtn = document.getElementById('dtwAiAttachRemove');
        if (rmBtn) rmBtn.disabled = aiBusy || aiAttachBusy;
        if (aiBusy && els.ai && els.ai.root) {
            var dropBox = els.ai.root.querySelector('.dtw-ai');
            if (dropBox) dropBox.classList.remove('dtw-ai-dropping');
        }
        if (aiBusy) {
            setAiState('');
        } else if (!aiStateKey) {
            setAiState('Готов');
        }
    }

    function aiStopScroll(resetTarget) {
        if (aiScrollRaf) { cancelAnimationFrame(aiScrollRaf); aiScrollRaf = 0; }
        aiScrollLastTs = 0;
        aiScrollActive = false;
        aiScrollFast = false;
        if (resetTarget) { aiScrollTarget = 0; aiScrollPos = 0; }
    }

    function aiScrollTo(target, fast) {
        if (!els.ai || !els.ai.dtwAiAnswer) return;
        var box = els.ai.dtwAiAnswer;
        aiScrollFast = !!fast;
        var max = Math.max(0, box.scrollHeight - box.clientHeight);
        if (!aiScrollActive) {
            aiScrollActive = true;
            aiScrollLastTs = 0;
            aiScrollTarget = box.scrollTop;
            aiScrollPos = box.scrollTop;
        }
        aiScrollTarget = clamp(Number(target) || 0, 0, max);
        if (!aiScrollRaf) aiScrollRaf = requestAnimationFrame(aiSmoothScrollStep);
    }

    function aiSmoothScrollStep(ts) {
        aiScrollRaf = 0;
        if (!els.ai || !els.ai.dtwAiAnswer) { aiStopScroll(false); return; }
        var box = els.ai.dtwAiAnswer;
        var dt = aiScrollLastTs ? clamp(ts - aiScrollLastTs, 8, 64) : 16;
        aiScrollLastTs = ts;
        var max = Math.max(0, box.scrollHeight - box.clientHeight);
        if (aiScrollTarget > max) aiScrollTarget = max;
        if (aiScrollTarget < 0) aiScrollTarget = 0;
        aiScrollPos = clamp(aiScrollPos, 0, max);
        var diff = aiScrollTarget - aiScrollPos;
        if (Math.abs(diff) < 0.1) {
            aiScrollPos = aiScrollTarget;
            box.scrollTop = aiScrollPos;
            aiStopScroll(false);
            return;
        }
        // Мягкое длинное затухание: колесо двигает цель маленькими шагами,
        // а лента догоняет её без рывков. Дробную позицию копим отдельно,
        // иначе округление scrollTop до целых пикселей съедает шаги у цели.
        var tau = aiScrollFast ? 95 : 260;
        var cap = aiScrollFast ? 0.34 : 0.16;
        var floor = aiScrollFast ? 0.025 : 0.012;
        var ease = 1 - Math.exp(-dt / tau);
        aiScrollPos += diff * Math.min(cap, Math.max(floor, ease));
        box.scrollTop = aiScrollPos;
        aiScrollRaf = requestAnimationFrame(aiSmoothScrollStep);
    }

    function aiWheel(e) {
        if (!els.ai || !els.ai.dtwAiAnswer) return;
        var box = els.ai.dtwAiAnswer;
        var max = Math.max(0, box.scrollHeight - box.clientHeight);
        if (e.ctrlKey || e.metaKey || max <= 0) return;
        e.preventDefault();
        var unit = e.deltaMode === 1 ? 20 : (e.deltaMode === 2 ? Math.max(40, box.clientHeight * 0.9) : 1);
        if (!aiScrollActive) {
            aiScrollActive = true;
            aiScrollLastTs = 0;
            aiScrollTarget = box.scrollTop;
            aiScrollPos = box.scrollTop;
        }
        aiScrollFast = false;
        aiScrollTarget = clamp(aiScrollTarget + e.deltaY * unit * 0.24, 0, max);
        if (!aiScrollRaf) aiScrollRaf = requestAnimationFrame(aiSmoothScrollStep);
    }

    // A handwritten or platform fallback font can have asymmetric ascender
    // metrics. Use a fixed local sample, never the typed prompt, to compensate
    // at most 2.5 CSS pixels. Recompute only when the chosen font/size loads or
    // changes; normal window resizing does not measure text or redraw it.
    function syncAiInputMetrics(force) {
        var e=els.ai&&els.ai.dtwAiInput; if (!e) return;
        var c=getComputedStyle(e), key=c.fontStyle+' '+c.fontWeight+' '+c.fontSize+' '+c.fontFamily;
        if (!force && key===aiInputFontKey) return;
        aiInputFontKey=key;
        var correction=0;
        try {
            var ctx=document.createElement('canvas').getContext('2d');
            if (ctx) {
                ctx.font=key; var m=ctx.measureText('Привет Ag');
                var d=((m.fontBoundingBoxAscent-m.fontBoundingBoxDescent)-
                    (m.actualBoundingBoxAscent-m.actualBoundingBoxDescent))/2;
                if (Number.isFinite(d)) correction=Math.max(-2.5,Math.min(2.5,d));
            }
        } catch(e) {}
        e.style.setProperty('--dtw-ai-pad-top',Math.max(0,-2*correction)+'px');
        e.style.setProperty('--dtw-ai-pad-bottom',Math.max(0,2*correction)+'px');
    }

    function toggleAiExpanded(open) {
        if (!els.ai || !els.ai.root) return;
        var next = (typeof open === 'boolean') ? open : !aiExpanded;
        if (next === aiExpanded) return;
        var root = els.ai.root;
        clearTimeout(aiGeometryTimer);
        root.classList.add('dtw-ai-geometry-transition');
        // Flush the old box before toggling the explicit reading-mode state.
        void root.offsetWidth;
        aiExpanded = next;
        root.classList.toggle('dtw-ai-expanded', aiExpanded);
        syncAiInputMetrics(false);
        aiGeometryTimer = setTimeout(function () {
            root.classList.remove('dtw-ai-geometry-transition');
            schedulePositions(false);
        }, 390);
        if (layer) layer.classList.toggle('dtw-ai-reading', aiExpanded);
        var btn = els.ai.dtwAiExpand;
        if (btn) {
            var label = T(aiExpanded ? 'Свернуть' : 'Развернуть');
            btn.setAttribute('aria-label', label);
            btn.title = label;
            btn.classList.toggle('active', aiExpanded);
        }
        if (els.ai && els.ai.dtwAiAnswer) {
            aiStopScroll(false);
            aiScrollTarget = els.ai.dtwAiAnswer.scrollTop;
            aiScrollPos = aiScrollTarget;
        }
    }

    function stopAiReveal() {
        if (aiStreamRaf) { cancelAnimationFrame(aiStreamRaf); aiStreamRaf = 0; }
        aiRevealAccum = 0;
        aiLastFrameTs = 0;
        aiTargetText = '';
        aiTargetGraphemes = [];
        aiRenderedText = '';
        aiRenderedGraphemeCount = 0;
        aiFinalPending = false;
        aiWaitingPlaceholder = false;
        aiWordEl = null;
    }

    function stopAiRevealKeepTarget() {
        if (aiStreamRaf) { cancelAnimationFrame(aiStreamRaf); aiStreamRaf = 0; }
        aiRevealAccum = 0;
        aiLastFrameTs = 0;
        aiRenderedText = '';
        aiRenderedGraphemeCount = 0;
        aiFinalPending = false;
        aiWaitingPlaceholder = false;
        aiCodeMode = false;
        aiWordEl = null;
        aiStopScroll(false);
    }

    function aiFail(message) {
        aiReq = '';
        stopAiReveal();
        aiCopyText = '';
        aiCodeMode = false;
        setAiCopyEnabled(false);
        aiPendingReady = null;
        aiPendingUpdate = null;
        aiStopScroll(true);
        setAiBusy(false);
        setAiState('Ошибка');
        if (els.ai && els.ai.dtwAiAnswer) {
            var box = els.ai.dtwAiAnswer;
            box.classList.remove('dtw-ai-idle', 'dtw-ai-loading');
            box.classList.add('dtw-ai-error');
            box.textContent = message;
        }
    }

    function aiTextNodeWithChars(units, startIndex, count) {
        if (!els.ai || !els.ai.dtwAiAnswer) return;
        var box = els.ai.dtwAiAnswer;
        var nearBottom = (box.scrollHeight - box.scrollTop - box.clientHeight) < 30;
        var frag = document.createDocumentFragment();
        var animated = [];
        var c = 0;
        for (var i = startIndex; i < startIndex + count && i < units.length; ++i) {
            var ch = units[i];
            if (/\s/.test(ch)) {
                frag.appendChild(document.createTextNode(ch));
                aiWordEl = null;
                continue;
            }
            if (!aiWordEl || !aiWordEl.parentNode) {
                aiWordEl = document.createElement('span');
                aiWordEl.className = 'dtw-ai-word';
                frag.appendChild(aiWordEl);
            }
            var sp = document.createElement('span');
            sp.className = 'dtw-ai-ch dtw-ai-new';
            sp.textContent = ch;
            if (aiTypingEnabled) sp.style.setProperty('--dt-i', String(Math.min(c, 7)));
            aiWordEl.appendChild(sp);
            animated.push(sp);
            ++c;
        }
        box.appendChild(frag);
        if (animated.length) {
            setTimeout(function () {
                for (var k = 0; k < animated.length; ++k) animated[k].classList.remove('dtw-ai-new');
            }, 1450);
        }
        if (nearBottom) {
            var maxScroll = Math.max(0, box.scrollHeight - box.clientHeight);
            if (!(aiScrollActive && aiScrollTarget < maxScroll - 5)) aiScrollTo(box.scrollHeight, true);
        }
    }

    function finishAiTyping() {
        if (!els.ai || !els.ai.dtwAiAnswer) return false;
        if (aiFinalPending && aiRenderedGraphemeCount >= aiTargetGraphemes.length) {
            stopAiReveal();
            aiReq = '';
            if (!aiBusy) setAiState('Готов');
            var box = els.ai.dtwAiAnswer;
            box.classList.remove('dtw-ai-loading', 'dtw-ai-error', 'dtw-ai-idle');
            setAiCopyEnabled(true);
            return true;
        }
        return false;
    }

    function aiRevealTick(ts) {
        aiStreamRaf = 0;
        if (!els.ai || !els.ai.dtwAiAnswer) return;
        if (!aiBusy && !aiFinalPending) return;
        var box = els.ai.dtwAiAnswer;
        var backlog = aiTargetGraphemes.length - aiRenderedGraphemeCount;
        if (backlog > 0) {
            if (aiWaitingPlaceholder) {
                box.textContent = '';
                aiWordEl = null;
                aiWaitingPlaceholder = false;
            }
            setAiState('Пишет…');
            var dt = aiLastFrameTs ? clamp(ts - aiLastFrameTs, 8, 80) : 16;
            aiLastFrameTs = ts;
            var maxCount = aiFinalPending ? 36 : 10;
            var rate = aiFinalPending ? 520 : 140;
            if (backlog > 400) rate += aiFinalPending ? 320 : 80;
            if (backlog > 1000) rate += aiFinalPending ? 360 : 140;
            aiRevealAccum += rate * dt / 1000;
            var count = Math.min(backlog, maxCount, Math.floor(aiRevealAccum));
            if (count <= 0) {
                count = 0;
            } else {
                aiRevealAccum -= count;
                aiTextNodeWithChars(aiTargetGraphemes, aiRenderedGraphemeCount, count);
                aiRenderedGraphemeCount += count;
                aiRenderedText = aiTargetGraphemes.slice(0, aiRenderedGraphemeCount).join('');
            }
            if (finishAiTyping()) return;
            if (aiRenderedGraphemeCount < aiTargetGraphemes.length || (aiFinalPending && aiRenderedGraphemeCount < aiTargetGraphemes.length)) {
                aiStreamRaf = requestAnimationFrame(aiRevealTick);
            } else {
                aiLastFrameTs = 0;
            }
        } else if (finishAiTyping()) {
            return;
        } else if (aiFinalPending) {
            aiStreamRaf = requestAnimationFrame(aiRevealTick);
        } else {
            aiLastFrameTs = 0;
        }
    }

    function kickAiReveal() {
        if (!aiStreamRaf && (aiBusy || aiFinalPending)) aiStreamRaf = requestAnimationFrame(aiRevealTick);
    }

    function aiCopyLegacy(text) {
        var ta = document.createElement('textarea');
        ta.value = text;
        ta.setAttribute('readonly', '');
        ta.style.cssText = 'position:fixed;left:-9999px;top:0;opacity:0;';
        document.body.appendChild(ta);
        ta.focus();
        ta.select();
        var ok = false;
        try { ok = document.execCommand('copy'); } catch (e) {}
        if (ta.parentNode) ta.parentNode.removeChild(ta);
        return ok;
    }

    function aiCopyWrite(text) {
        function localFallback() {
            if (navigator.clipboard && typeof navigator.clipboard.writeText === 'function') {
                return navigator.clipboard.writeText(text).then(function () { return true; }, function () {
                    if (aiCopyLegacy(text)) return true;
                    throw new Error('copy failed');
                });
            }
            if (aiCopyLegacy(text)) return Promise.resolve(true);
            return Promise.reject(new Error('copy failed'));
        }
        try {
            if (window.deep && typeof window.deep.copyTextToClipboard === 'function') {
                var r = window.deep.copyTextToClipboard(text);
                if (r && typeof r.then === 'function') {
                    return r.then(function (ok) {
                        return ok ? true : localFallback();
                    }, function () { return localFallback(); });
                }
                if (r) return Promise.resolve(true);
            }
        } catch (e) {}
        return localFallback();
    }

    function setAiCopyEnabled(on) {
        if (!els.ai || !els.ai.dtwAiCopy) return;
        els.ai.dtwAiCopy.disabled = !on;
        els.ai.dtwAiCopy.classList.toggle('ready', !!on);
    }

    function aiPlainCopyText() {
        var raw = aiCopyText || '';
        raw = raw.replace(/```[^\n`]*\n?/g, '').replace(/```/g, '');
        raw = raw.replace(/\n{3,}/g, '\n\n').trim();
        return raw;
    }

    function aiFlashCopyButton(btn, labelEl, ok) {
        if (!btn) return;
        btn.classList.toggle('copied', ok !== false);
        if (labelEl) labelEl.textContent = ok === false ? T('Не удалось скопировать') : T('Скопировано');
        clearTimeout(btn._copyTimer);
        btn._copyTimer = setTimeout(function () {
            btn.classList.remove('copied');
            if (labelEl) {
                var base = T(labelEl.classList.contains('dtw-ai-copy-label') ? 'Скопировать текст' : 'Скопировать код');
                labelEl.textContent = base;
            }
        }, 1600);
    }

    function copyAiAnswer() {
        var text = aiPlainCopyText();
        if (!text || !els.ai || !els.ai.dtwAiCopy) return;
        var btn = els.ai.dtwAiCopy;
        var label = btn.querySelector('.dtw-ai-copy-label');
        aiCopyWrite(text).then(function () {
            aiFlashCopyButton(btn, label, true);
        }).catch(function () {
            aiFlashCopyButton(btn, label, false);
        });
    }

    function aiAppendCodeBlock(box, lang, code) {
        var wrap = document.createElement('div');
        wrap.className = 'dtw-ai-code';
        var head = document.createElement('div');
        head.className = 'dtw-ai-code-head';
        var langEl = document.createElement('span');
        langEl.className = 'dtw-ai-code-lang';
        var langText = (lang || '').trim();
        langEl.textContent = langText || 'code';
        var btn = document.createElement('button');
        btn.type = 'button';
        btn.className = 'dtw-ai-code-copy';
        btn.setAttribute('data-dtw-nodrag', '');
        btn.setAttribute('aria-label', T('Скопировать код'));
        btn.textContent = T('Скопировать код');
        var codeText = (code || '').replace(/\n+$/, '');
        btn.addEventListener('click', function (e) {
            e.preventDefault();
            e.stopPropagation();
            aiCopyWrite(codeText).then(function () {
                aiFlashCopyButton(btn, btn, true);
            }).catch(function () {
                aiFlashCopyButton(btn, btn, false);
            });
        });
        head.appendChild(langEl);
        head.appendChild(btn);
        var pre = document.createElement('pre');
        var codeEl = document.createElement('code');
        codeEl.textContent = codeText;
        pre.appendChild(codeEl);
        wrap.appendChild(head);
        wrap.appendChild(pre);
        box.appendChild(wrap);
    }

    function aiRenderFormatted(box, text) {
        box.textContent = '';
        aiWordEl = null;
        var fence = /```([^\n`]*)\n?([\s\S]*?)(?:```|$)/g;
        var last = 0;
        var m;
        while ((m = fence.exec(text)) !== null) {
            var before = text.slice(last, m.index);
            if (before) {
                var cleanBefore = before.replace(/^\n+/, '').replace(/\n+$/, '');
                if (cleanBefore) box.appendChild(document.createTextNode(cleanBefore + '\n'));
            }
            aiAppendCodeBlock(box, m[1], m[2]);
            last = fence.lastIndex;
            if (m[0].length === 0) fence.lastIndex++;
        }
        var tail = text.slice(last).replace(/^\n+/, '');
        if (tail) box.appendChild(document.createTextNode(tail));
    }

    function updateAiTarget(text) {
        if (!els.ai || !els.ai.dtwAiAnswer) return;
        if (!aiBusy && !aiFinalPending) return;
        var box = els.ai.dtwAiAnswer;
        var wasCode = aiCodeMode;
        if (aiRenderedText && text.indexOf(aiRenderedText) !== 0) {
            stopAiRevealKeepTarget();
            box.textContent = '';
            aiWordEl = null;
            aiStopScroll(true);
            box.scrollTop = 0;
        }
        if (text.indexOf('```') >= 0) {
            if (aiStreamRaf) { cancelAnimationFrame(aiStreamRaf); aiStreamRaf = 0; }
            aiRevealAccum = 0;
            aiLastFrameTs = 0;
            aiRenderedText = '';
            aiRenderedGraphemeCount = 0;
            aiFinalPending = false;
            aiWaitingPlaceholder = false;
            aiWordEl = null;
            aiCodeMode = true;
            aiTargetText = text;
            aiTargetGraphemes = [];
            aiStopScroll(true);
            box.scrollTop = 0;
            aiRenderFormatted(box, text);
            setAiState('Пишет…');
            return;
        }
        if (wasCode) {
            box.textContent = '';
            aiWordEl = null;
            aiStopScroll(true);
            box.scrollTop = 0;
        }
        aiCodeMode = false;
        aiTargetText = text;
        aiTargetGraphemes = aiGraphemes(text);
        if (aiWaitingPlaceholder) {
            box.textContent = '';
            aiWordEl = null;
            aiWaitingPlaceholder = false;
            aiStopScroll(true);
            box.scrollTop = 0;
        }
        kickAiReveal();
    }

    function applyAiAnswer(reqId, answer, error) {
        if (!reqId || reqId !== aiReq) return;
        if (error) { aiFail(error); return; }
        aiCopyText = answer || '';
        updateAiTarget(answer || '');
        if (aiAttachmentInfo) clearAiAttachmentUi(false);
        if (els.ai && els.ai.dtwAiInput) els.ai.dtwAiInput.value = '';
        if (aiCodeMode) {
            setAiBusy(false);
            setAiState('Готов');
            var cbox = els.ai.dtwAiAnswer;
            if (cbox) cbox.classList.remove('dtw-ai-loading', 'dtw-ai-error', 'dtw-ai-idle');
            aiFinalPending = false;
            aiReq = '';
            setAiCopyEnabled(true);
            return;
        }
        aiFinalPending = true;
        setAiBusy(false);
        setAiState('Пишет…');
        kickAiReveal();
        finishAiTyping();
    }

    function bindAiBridge() {
        if (aiBound || !window.deep) return;
        var d = window.deep;
        if (!d.aiAnswerReady || typeof d.aiAnswerReady.connect !== 'function') return;
        try {
            if (d.aiAnswerUpdate && typeof d.aiAnswerUpdate.connect === 'function') {
                d.aiAnswerUpdate.connect(function (reqId, text) {
                    if (!reqId || !aiBusy) return;
                    if (reqId !== aiReq) {
                        if (!aiReq) aiPendingUpdate = { reqId: String(reqId), text: text || '' };
                        return;
                    }
                    updateAiTarget(text || '');
                });
            }
            d.aiAnswerReady.connect(function (reqId, answer, error) {
                if (!reqId) return;
                if (!aiReq && aiBusy) {
                    aiPendingReady = { reqId: String(reqId), answer: answer || '', error: error || '' };
                    return;
                }
                applyAiAnswer(reqId, answer, error);
            });
            aiBound = true;
        } catch (e) {}
    }

    function aiFormatFileSize(bytes) {
        var n = Number(bytes) || 0;
        if (n < 1024) return n + ' Б';
        if (n < 1024 * 1024) return (n / 1024).toFixed(n < 10240 ? 1 : 0) + ' КБ';
        return (n / (1024 * 1024)).toFixed(1) + ' МБ';
    }
    function renderAiAttachment() {
        var chip = document.getElementById('dtwAiAttachChip');
        if (!chip) return;
        var thumb = document.getElementById('dtwAiAttachThumb');
        var ext = document.getElementById('dtwAiAttachExt');
        var nameEl = document.getElementById('dtwAiAttachName');
        var sizeEl = document.getElementById('dtwAiAttachSize');
        var root = document.querySelector('.widget[data-id="ai"]');
        if (root) root.classList.toggle('dtw-ai-has-attachment', !!aiAttachmentInfo);
        if (!aiAttachmentInfo) {
            chip.hidden = true;
            return;
        }
        chip.hidden = false;
        if (nameEl) nameEl.textContent = aiAttachmentInfo.name || 'Файл';
        if (sizeEl) sizeEl.textContent = aiFormatFileSize(aiAttachmentInfo.size);
        if (aiAttachmentInfo.thumb && thumb) {
            thumb.src = aiAttachmentInfo.thumb;
            thumb.hidden = false;
            if (ext) ext.hidden = true;
        } else {
            if (thumb) {
                thumb.removeAttribute('src');
                thumb.hidden = true;
            }
            if (ext) {
                var parts = (aiAttachmentInfo.name || '').split('.');
                var e = parts.length > 1 ? parts.pop() : '';
                e = (e || aiAttachmentInfo.kind || 'FILE').toUpperCase();
                if (e.length > 5) e = e.slice(0, 5);
                ext.textContent = e;
                ext.hidden = false;
            }
        }
    }
    function setAiAttachBusy(on) {
        aiAttachBusy = !!on;
        var btn = document.getElementById('dtwAiAttach');
        if (btn) btn.disabled = aiAttachBusy || aiBusy;
        var rm = document.getElementById('dtwAiAttachRemove');
        if (rm) rm.disabled = aiAttachBusy || aiBusy;
    }
    function clearAiAttachmentUi(clearBridge) {
        aiAttachmentInfo = null;
        renderAiAttachment();
        if (clearBridge && window.deep && typeof window.deep.clearAiAttachment === 'function') {
            try { window.deep.clearAiAttachment(); } catch (e) {}
        }
    }
    function applyAiAttachmentResult(res) {
        if (!res) return;
        if (res.cancelled) return;
        if (!res.ok) {
            aiFail(res.error || 'Не удалось прикрепить файл.');
            return;
        }
        aiAttachmentInfo = {
            name: res.name || 'Файл',
            mime: res.mime || '',
            kind: res.kind || 'file',
            size: Number(res.size) || 0,
            thumb: res.thumb || ''
        };
        renderAiAttachment();
    }
    function applyAiAttachmentPromise(p) {
        setAiAttachBusy(true);
        if (p && typeof p.then === 'function') {
            p.then(function (res) {
                applyAiAttachmentResult(res);
                setAiAttachBusy(false);
            }, function () {
                setAiAttachBusy(false);
                aiFail('Не удалось прикрепить файл.');
            });
        } else {
            applyAiAttachmentResult(p);
            setAiAttachBusy(false);
        }
    }
    function pickAiAttachmentUi() {
        if (aiBusy || aiAttachBusy) return;
        if (!window.deep || typeof window.deep.pickAiAttachment !== 'function') {
            aiFail('DeepTiz AI временно недоступен.');
            return;
        }
        try {
            applyAiAttachmentPromise(window.deep.pickAiAttachment());
        } catch (e) {
            setAiAttachBusy(false);
            aiFail('Не удалось открыть выбор файла.');
        }
    }
    function setAiAttachmentFromBase64(name, mime, b64) {
        if (aiBusy || aiAttachBusy) return;
        if (!window.deep || typeof window.deep.setAiAttachmentData !== 'function') {
            aiFail('DeepTiz AI временно недоступен.');
            return;
        }
        try {
            applyAiAttachmentPromise(window.deep.setAiAttachmentData(name || 'clipboard.png', mime || 'application/octet-stream', b64 || ''));
        } catch (e) {
            setAiAttachBusy(false);
            aiFail('Не удалось прикрепить файл.');
        }
    }
    function readAiFileAttachment(file, fromPaste) {
        if (!file) return;
        if (aiBusy || aiAttachBusy) return;
        if (file.size > 20 * 1024 * 1024) {
            aiFail('Файл больше 20 МБ.');
            return;
        }
        // A single 20 MiB file previously crossed the WebChannel as one
        // ~27 MiB Base64 string, creating multiple native/renderer copies.
        // Slice the file into bounded requests; only finalize after the
        // original bytes have been collected and checked by the bridge.
        if (file.size > 1024 * 1024 && window.deep &&
            typeof window.deep.beginAiAttachmentTransfer === 'function' &&
            typeof window.deep.appendAiAttachmentTransfer === 'function') {
            var bridge = window.deep;
            var token = '';
            var offset = 0;
            var chunk = 1024 * 1024;
            setAiAttachBusy(true);
            var fail = function () {
                if (token) {
                    try { bridge.cancelAiAttachmentTransfer(token); } catch (e) {}
                }
                setAiAttachBusy(false);
                aiFail('Не удалось прикрепить файл.');
            };
            var readChunk = function () {
                var end = Math.min(file.size, offset + chunk);
                var reader = new FileReader();
                reader.onerror = fail;
                reader.onload = async function () {
                    try {
                        var m = String(reader.result || '').match(/^data:([^;,]*)(?:;[^,]*)?;base64,(.*)$/);
                        if (!m || !m[2]) { fail(); return; }
                        if (!token) {
                            token = await bridge.beginAiAttachmentTransfer(
                                file.name || (fromPaste ? 'clipboard.png' : 'file'),
                                m[1] || file.type || 'application/octet-stream',
                                file.size);
                            if (!token) { fail(); return; }
                        }
                        var res = await bridge.appendAiAttachmentTransfer(token, m[2]);
                        if (!res || !res.ok) {
                            if (res) applyAiAttachmentResult(res);
                            else aiFail('Не удалось прикрепить файл.');
                            try { bridge.cancelAiAttachmentTransfer(token); } catch (e) {}
                            setAiAttachBusy(false);
                            return;
                        }
                        if (res.done) {
                            applyAiAttachmentResult(res);
                            setAiAttachBusy(false);
                            return;
                        }
                        offset = end;
                        if (offset >= file.size) { fail(); return; }
                        readChunk();
                    } catch (e) { fail(); }
                };
                try { reader.readAsDataURL(file.slice(offset, end, file.type)); } catch (e) { fail(); }
            };
            readChunk();
            return;
        }
        var reader = new FileReader();
        reader.onload = function () {
            var dataUrl = String(reader.result || '');
            var m = dataUrl.match(/^data:([^;,]*)(?:;[^,]*)?;base64,(.*)$/);
            var mime = (m && m[1]) ? m[1] : (file.type || 'application/octet-stream');
            var b64 = m ? m[2] : '';
            if (!b64) { aiFail('Не удалось прочитать файл.'); return; }
            setAiAttachmentFromBase64(file.name || (fromPaste ? 'clipboard.png' : 'file'), mime, b64);
        };
        reader.onerror = function () { aiFail('Не удалось прочитать файл.'); };
        try { reader.readAsDataURL(file); } catch (e) { aiFail('Не удалось прочитать файл.'); }
    }
    function setAiLoadingPlaceholder() {
        var box = els.ai && els.ai.dtwAiAnswer;
        if (!box) return;
        var label = T('Секунду…');
        box.textContent = '';
        var sr = document.createElement('span');
        sr.className = 'dtw-ai-sr';
        sr.textContent = label;
        var visual = document.createElement('span');
        visual.className = 'dtw-ai-loading-visual';
        visual.setAttribute('aria-hidden', 'true');
        Array.from(label).forEach(function (ch, i) {
            var sp = document.createElement('span');
            sp.className = (ch === '…' || ch === '.') ? 'dtw-ai-loading-dot' : 'dtw-ai-loading-ch';
            sp.style.setProperty('--i', String(i));
            sp.textContent = ch;
            visual.appendChild(sp);
        });
        box.appendChild(sr);
        box.appendChild(visual);
    }

    function submitAi() {
        if (aiBusy) return;
        bindAiBridge();
        aiReq = '';
        aiPendingReady = null;
        aiPendingUpdate = null;
        aiCopyText = '';
        aiCodeMode = false;
        setAiCopyEnabled(false);
        var q = (els.ai.dtwAiInput.value || '').trim();
        if (!q && !aiAttachmentInfo) { els.ai.dtwAiInput.focus(); return; }
        if (!window.deep || typeof window.deep.askAi !== 'function') {
            aiFail(T('DeepTiz AI временно недоступен.'));
            return;
        }
        var box = els.ai.dtwAiAnswer;
        stopAiReveal();
        aiStopScroll(true);
        if (box) box.scrollTop = 0;
        aiWaitingPlaceholder = true;
        box.classList.remove('dtw-ai-idle', 'dtw-ai-error', 'dtw-ai-loading');
        box.classList.add('dtw-ai-loading');
        setAiLoadingPlaceholder();
        setAiBusy(true);
        var p;
        try { p = window.deep.askAi(q); }
        catch (e) { aiFail(T('Не удалось отправить запрос. Попробуйте ещё раз.')); return; }
        function acceptRid(rid) {
            if (!aiBusy) return;
            if (!rid) { aiFail(T('Не удалось отправить запрос. Попробуйте ещё раз.')); return; }
            aiReq = String(rid);
            if (aiAttachmentInfo) clearAiAttachmentUi(false);
            if (aiPendingUpdate && aiPendingUpdate.reqId === aiReq) {
                var pu = aiPendingUpdate;
                aiPendingUpdate = null;
                updateAiTarget(pu.text);
            }
            if (aiPendingReady && aiPendingReady.reqId === aiReq) {
                var pr = aiPendingReady;
                aiPendingReady = null;
                applyAiAnswer(pr.reqId, pr.answer, pr.error);
            }
        }
        if (p && typeof p.then === 'function') {
            p.then(acceptRid).catch(function () {
                if (aiBusy) aiFail(T('Не удалось отправить запрос. Попробуйте ещё раз.'));
            });
        } else {
            acceptRid(p);
        }
    }

    /* ----------------------------- геометрия и drag ---------------------------- */

    function defaultPos(id, W, H, sizes) {
        function size(other) { return sizes[other] || [0, 0]; }
        var own = size(id), w = own[0], h = own[1];
        var m = 22;
        if (id === 'clock') return [m, 20];
        if (id === 'calendar') return [W - w - m, 20];
        if (id === 'quote') return [(W - w) / 2, 20];
        if (id === 'day') return [m, 20 + size('clock')[1] + 16];
        if (id === 'focus') return [W - w - m, 20 + size('calendar')[1] + 16];
        if (id === 'stopwatch') return [m, H - h - 28];
        if (id === 'note') return [W - w - m, H - h - 28];
        if (id === 'countdown') return [(W - w) / 2, H - h - 26];
        if (id === 'ai') {
            var y = 20 + size('clock')[1] + 16 + size('day')[1] + 16;
            var maxY = H - h - 28 - size('stopwatch')[1] - 16;
            if (maxY >= 20 && y > maxY) y = maxY;
            return [m, y];
        }
        return [m, m];
    }

    function savedSize(id) {
        var item = layout && layout[id];
        if (!Array.isArray(item) || item.length < 4) return null;
        var w = Number(item[2]), h = Number(item[3]);
        return Number.isFinite(w) && Number.isFinite(h) && w > 0 && h > 0 ? [w, h] : null;
    }

    function minSize(id) {
        if (FLEX_MIN[id]) return FLEX_MIN[id];
        return BASE_SIZE[id].map(function (v) { return Math.ceil(v * .70); });
    }

    function setWidgetSize(id, size) {
        var el = els[id].root;
        el.classList.toggle('dtw-custom-size', !!size);
        el.classList.toggle('dtw-fixed-content', !!size && !FLEX_MIN[id]);
        if (!size) {
            ['--dtw-w','--dtw-h','--dtw-content-w','--dtw-content-h','--dtw-content-scale'].forEach(function (key) { el.style.removeProperty(key); });
            return;
        }
        var W = Math.max(1, window.innerWidth), H = Math.max(1, window.innerHeight);
        var min = minSize(id);
        var w = Math.round(clamp(size[0], Math.min(min[0], W), Math.min(1200, W)));
        var h = Math.round(clamp(size[1], Math.min(min[1], H), Math.min(950, H)));
        el.style.setProperty('--dtw-w', w + 'px');
        el.style.setProperty('--dtw-h', h + 'px');
        if (!FLEX_MIN[id]) {
            var base = BASE_SIZE[id];
            el.style.setProperty('--dtw-content-w', (base[0] - 30) + 'px');
            el.style.setProperty('--dtw-content-h', (base[1] - 30) + 'px');
            el.style.setProperty('--dtw-content-scale', String(Math.max(.10, Math.min(3, (w - 24) / (base[0] - 30), (h - 24) / (base[1] - 30)))));
        }
    }

    function stopAiGeometryTransition() {
        clearTimeout(aiGeometryTimer);
        if (els.ai && els.ai.root) els.ai.root.classList.remove('dtw-ai-geometry-transition');
    }

    function schedulePositions(viewportChanged) {
        if (viewportChanged) stopAiGeometryTransition();
        layoutPending = true;
        if (layoutRaf || dragging || !built) return;
        layoutRaf = requestAnimationFrame(function () {
            layoutRaf = 0;
            if (dragging || !layoutPending) return;
            layoutPending = false;
            applyPositions();
        });
    }

    function preferredRects(sizes, W, H) {
        return IDS.filter(function (id) { return !hiddenIds[id] && sizes[id]; }).map(function (id) {
            var w = sizes[id][0], h = sizes[id][1], x, y;
            var saved = customLayout && Array.isArray(layout[id]) ? layout[id] : null;
            if (saved && saved.length >= 2 && isFinite(Number(saved[0])) && isFinite(Number(saved[1]))) {
                x = Number(saved[0]) * Math.max(0, W - w);
                y = Number(saved[1]) * Math.max(0, H - h);
            } else {
                var p = defaultPos(id, W, H, sizes); x = p[0]; y = p[1];
            }
            return {id:id,x:Math.round(clamp(x,0,Math.max(0,W-w))),
                y:Math.round(clamp(y,0,Math.max(0,H-h))),w:w,h:h};
        });
    }

    function rectObstacle(r, gap) {
        return {left:r.x-gap,top:r.y-gap,right:r.x+r.w+gap,bottom:r.y+r.h+gap,id:r.id};
    }

    function hasWidgetOverlap(rects, W, H) {
        var placed = [];
        for (var i = 0; i < rects.length; ++i) {
            var r = rects[i];
            if (r.w > W || r.h > H || collidesAny(r.x,r.y,r.w,r.h,placed)) return true;
            placed.push(rectObstacle(r,0));
        }
        return false;
    }

    // Preserve the ordinary user's exact positions unless they actually
    // collide. During a resize, try the nearest legal edge intersections
    // instead of letting independently normalized positions overlap.
    function findFreePosition(r, obs, W, H) {
        if (r.w > W || r.h > H) return null;
        if (!collidesAny(r.x,r.y,r.w,r.h,obs)) return r;
        var maxX = W-r.w, maxY = H-r.h;
        var xs = [r.x,0,maxX], ys = [r.y,0,maxY];
        obs.forEach(function (o) {
            xs.push(Math.floor(o.left-r.w),Math.ceil(o.right));
            ys.push(Math.floor(o.top-r.h),Math.ceil(o.bottom));
        });
        xs = Array.from(new Set(xs.map(function (x) { return clamp(x,0,maxX); })));
        ys = Array.from(new Set(ys.map(function (y) { return clamp(y,0,maxY); })));
        var best = null, cost = Infinity;
        xs.forEach(function (x) { ys.forEach(function (y) {
            var d = (x-r.x)*(x-r.x)+(y-r.y)*(y-r.y);
            if (d >= cost || collidesAny(x,y,r.w,r.h,obs)) return;
            cost = d; best = {id:r.id,x:x,y:y,w:r.w,h:r.h};
        }); });
        return best;
    }

    function packRects(rects, protectedBoxes, W, H, priority) {
        var obstacles = protectedBoxes.slice(), placed = {}, missing = [], cost = 0;
        var ordered = rects.slice();
        if (priority) {
            // If space is cramped, preserve the active/AI card and then pack
            // larger rectangles first. Never modify the saved layout here.
            var active = document.activeElement && document.activeElement.closest('.widget');
            var aid = active && active.dataset.id;
            function rank(r) { return r.id === aid ? 2 : (r.id === 'ai' ? 1 : 0); }
            var topOrder = ['ai','day','countdown','quote','calendar','note','clock','focus','stopwatch'];
            ordered.sort(function (a,b) {
                return rank(b)-rank(a) || (priority==='top'
                    ? topOrder.indexOf(a.id)-topOrder.indexOf(b.id) : b.w*b.h-a.w*a.h);
            });
        }
        ordered.forEach(function (r) {
            var p = findFreePosition(r,obstacles,W,H);
            if (!p) { missing.push(r.id); return; }
            placed[r.id] = p; obstacles.push(rectObstacle(p,COLLISION_GAP));
            cost += (p.x-r.x)*(p.x-r.x)+(p.y-r.y)*(p.y-r.y);
        });
        return {placed:placed,missing:missing,cost:cost};
    }

    function actualContentBoxes(pad) {
        if (pad === undefined) pad = 8;
        return ['.nt-brand','#searchForm','#quickLinks'].map(function (sel) {
            var el = document.querySelector(sel); if (!el) return null;
            var b = el.getBoundingClientRect(); if (b.width<2 || b.height<2) return null;
            return {left:b.left-pad,top:b.top-pad,right:b.right+pad,bottom:b.bottom+pad,id:'content'};
        }).filter(Boolean);
    }

    function compactSizes(normal, fraction, W, H) {
        var out = {};
        IDS.forEach(function (id) {
            if (!normal[id]) return;
            var sz = normal[id], low = minSize(id);
            out[id] = sz.map(function (v,i) {
                var min = Math.min(low[i],i?H:W);
                return Math.max(min,Math.round(min+(Math.max(v,min)-min)*fraction));
            });
        });
        return out;
    }

    function chooseLayout(normal, W, H) {
        var prefs = preferredRects(normal,W,H);
        if (!hasWidgetOverlap(prefs,W,H)) {
            var same = {}; prefs.forEach(function (r) { same[r.id]=r; });
            return {placed:same,missing:[],sizes:normal};
        }
        var pr = protectedRect(), strict = pr?[pr]:[], loose = actualContentBoxes();
        var best = null;
        function better(a,b) {
            if (!b) return true;
            // Prefer a fitting AI card if the viewport is physically too small.
            var active=document.activeElement&&document.activeElement.closest('.widget');
            var aid=active&&active.dataset.id;
            if (aid && !!a.placed[aid] !== !!b.placed[aid]) return !!a.placed[aid];
            if (!!a.placed.ai !== !!b.placed.ai) return !!a.placed.ai;
            if (a.missing.length !== b.missing.length) return a.missing.length < b.missing.length;
            return a.cost < b.cost;
        }
        // Only compact the presentation if full-size cards cannot fit.
        var factors = [1,.85,.65,.40,0];
        for (var i=0;i<factors.length;++i) {
            var sizes = factors[i]===1 ? normal : compactSizes(normal,factors[i],W,H);
            var rects = preferredRects(sizes,W,H);
            var contentOptions = [strict,loose], viable=null;
            for (var j=0;j<contentOptions.length;++j) {
                var first = packRects(rects,contentOptions[j],W,H,false);
                var second = first.missing.length ? packRects(rects,contentOptions[j],W,H,true) : first;
                var p = better(second,first)?second:first; p.sizes=sizes;
                if (!p.missing.length && better(p,viable)) viable=p;
                if (better(p,best)) best=p;
            }
            // Of the legal same-size placements, keep the one closest to the
            // saved/default geometry. In particular do not slide a left-column
            // card sideways because of empty space in the combined centre box.
            if (viable) return viable;
            if (i===factors.length-1) {
                // On the minimum supported window, the short compact cards
                // can fit in the narrow band above the search. Try an alternate
                // deterministic order before temporarily omitting anything.
                // Reduce only the optional content padding (actual content
                // rectangles and 6px inter-card gaps remain protected).
                var tight=actualContentBoxes(0);
                var last=packRects(rects,tight,W,H,'top'); last.sizes=sizes;
                if (!last.missing.length) return last;
                if (better(last,best)) best=last;
            }
        }
        return best;
    }

    function setCompactShelf(enabled, W, H, height) {
        var root=document.documentElement, changed=compactShelf!==enabled;
        compactShelf=enabled;
        root.classList.toggle('dtw-compact-shelf',enabled);
        layer.classList.toggle('dtw-compact-shelf',enabled);
        if (enabled) {
            root.style.setProperty('--dtw-shelf-height',height+'px');
            shelfViewport=[W,H];
        } else {
            root.style.removeProperty('--dtw-shelf-height');
            root.style.removeProperty('--dtw-shelf-page-height'); shelfViewport=[0,0];
            if (changed) {
                // Exiting the temporary shelf must restore the ordinary, fixed
                // start page position rather than retain a scrolled offset.
                try { window.scrollTo({left:0,top:0,behavior:'instant'}); }
                catch(e) { window.scrollTo(0,0); }
            }
        }
    }

    function chooseShelfLayout(normal, W, H) {
        // AI must stay usable even if no normal placement can avoid the
        // centre. The whole start block follows this temporary card band,
        // allowing normal document scrolling only if total height requires it.
        var height=minSize('ai')[1]+24;
        setCompactShelf(true,W,H,height);
        // Reserve the local 9px scrollbar gutter even if it is about to
        // appear, so the rightmost compact card is never clipped by it.
        var width=Math.max(1,Math.min(document.documentElement.clientWidth||W,W-10));
        var sizes=compactSizes(normal,0,width,height);
        var aiSize=[Math.min(minSize('ai')[0],Math.max(1,width)),minSize('ai')[1]];
        sizes.ai=aiSize;
        var ai={id:'ai',x:Math.min(22,Math.max(0,width-aiSize[0])),y:12,w:aiSize[0],h:aiSize[1]};
        var others=preferredRects(sizes,width,height).filter(function(r){return r.id!=='ai';});
        var plan=packRects(others,[rectObstacle(ai,COLLISION_GAP)],width,height,true);
        plan.placed.ai=ai; plan.sizes=sizes;
        // Keep all other cards accessible without crowding the input/search.
        // Any cards not fitting the top band go into compact rows below the
        // actual start block, using document coordinates rather than clipping
        // them behind the fixed viewport. No saved hide flags are changed.
        var center=document.querySelector('.nt');
        var centerBottom=center ? Math.ceil(center.getBoundingClientRect().bottom+window.scrollY) : height;
        var y=Math.max(height,centerBottom)+12,x=12,rowHeight=0;
        plan.missing.forEach(function(id){
            var sz=sizes[id], w=sz[0], h=sz[1];
            if (x>12 && x+w>width-12) {x=12;y+=rowHeight+12;rowHeight=0;}
            var px=Math.min(x,Math.max(0,width-w));
            plan.placed[id]={id:id,x:px,y:y,w:w,h:h};
            x+=w+12;rowHeight=Math.max(rowHeight,h);
        });
        var pageHeight=Math.max(H,centerBottom,plan.missing.length?y+rowHeight+12:0);
        document.documentElement.style.setProperty('--dtw-shelf-page-height',pageHeight+'px');
        plan.missing=[];
        return plan;
    }

    function applyPositions() {
        if (!built || dragging) return;
        var W = window.innerWidth, H = window.innerHeight;
        if (W < 1 || H < 1) return;
        // At an unchanged tiny viewport do not toggle the compact block on
        // every ResizeObserver notification (and do not reset user scrolling).
        // A genuine viewport change remeasures the ordinary layout first.
        var keepShelf=compactShelf && current.enabled && !hiddenIds.ai &&
            shelfViewport[0]===W && shelfViewport[1]===H;
        if (compactShelf&&!keepShelf) setCompactShelf(false);
        var normal = {};
        IDS.forEach(function (id) { setWidgetSize(id,savedSize(id)); });
        IDS.forEach(function (id) {
            if (hiddenIds[id]) return;
            var el = els[id].root;
            if (id === 'ai' && aiExpanded) {
                var sz = savedSize(id)||BASE_SIZE[id];
                normal[id]=[Math.min(W,sz[0]),Math.min(H,sz[1])];
            } else normal[id]=[el.offsetWidth,el.offsetHeight];
        });
        var plan = keepShelf ? chooseShelfLayout(normal,W,H) : chooseLayout(normal,W,H);
        if (!plan) return;
        if (!keepShelf && current.enabled && !hiddenIds.ai && !plan.placed.ai)
            plan=chooseShelfLayout(normal,W,H);
        IDS.forEach(function (id) {
            if (hiddenIds[id]) return;
            var el=els[id].root, p=plan.placed[id], overflow=!p && !(id==='ai'&&aiExpanded);
            el.classList.toggle('dtw-layout-overflow',overflow);
            el.inert=overflow;
            if (!p) return;
            var sz=plan.sizes[id], base=normal[id];
            if (sz[0]!==base[0] || sz[1]!==base[1]) setWidgetSize(id,sz);
            el.style.left=p.x+'px'; el.style.top=p.y+'px';
        });
    }

    function saveLayout(changedIds) {
        if (!built) return;
        var W = window.innerWidth, H = window.innerHeight;
        var changed = Array.isArray(changedIds)?changedIds:[changedIds];
        var obj = {};
        // Reflow is deliberately ephemeral. Save only a card the user moved
        // or resized, never another card's temporary displaced position/size.
        IDS.forEach(function (id) {
            if (Array.isArray(layout[id])) obj[id]=layout[id].slice();
            if (changed.indexOf(id)<0 || hiddenIds[id] || (id==='ai'&&aiExpanded)) return;
            var el=els[id].root;
            if (el.classList.contains('dtw-layout-overflow')) return;
            var w=el.offsetWidth,h=el.offsetHeight;
            var x=parseFloat(el.style.left)||0,y=parseFloat(el.style.top)||0;
            obj[id]=[W-w>1?round4(clamp(x/(W-w),0,1)):0,
                H-h>1?round4(clamp(y/(H-h),0,1)):0];
            var sz=savedSize(id);
            if(sz)obj[id].push(Math.round(sz[0]),Math.round(sz[1]));
        });
        var json=JSON.stringify(obj); layout=obj; customLayout=true;
        ownLayout=json;lastLayoutStr=json;
        if(window.deep&&typeof deep.setSetting==='function'){
            try{var p=deep.setSetting('newTabWidgetsLayout',json);if(p&&p.catch)p.catch(function(){});}catch(e){}
        }
    }

    function scheduleSave(id) {
        pendingSaveIds[id]=true;
        clearTimeout(saveTimer);
        saveTimer=setTimeout(function(){var ids=Object.keys(pendingSaveIds);pendingSaveIds={};saveLayout(ids);},260);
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
            if (!el || el.classList.contains('dtw-hidden') || el.classList.contains('dtw-layout-overflow')) return;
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

    function resizeRect(d, dx, dy) {
        var start = d.startRect;
        var west = d.corner.charAt(1) === 'w', north = d.corner.charAt(0) === 'n';
        var anchorX = west ? start.x + start.w : start.x;
        var anchorY = north ? start.y + start.h : start.y;
        var maxW = Math.max(1, Math.min(1200, west ? anchorX : window.innerWidth - anchorX));
        var maxH = Math.max(1, Math.min(950, north ? anchorY : window.innerHeight - anchorY));
        var low = minSize(d.id);
        var w = Math.round(clamp(start.w + (west ? -dx : dx), Math.min(low[0], maxW, start.w), maxW));
        var h = Math.round(clamp(start.h + (north ? -dy : dy), Math.min(low[1], maxH, start.h), maxH));
        return {x:west ? anchorX-w : anchorX, y:north ? anchorY-h : anchorY, w:w, h:h};
    }

    function overlapArea(r, o) {
        return Math.max(0, Math.min(r.x+r.w, o.right)-Math.max(r.x, o.left)) *
            Math.max(0, Math.min(r.y+r.h, o.bottom)-Math.max(r.y, o.top));
    }

    function constrainResize(d, target) {
        // A cramped existing layout may already overlap; shrinking may reduce
        // that overlap, but resize must never introduce or increase it.
        function legal(r) {
            return d.obs.every(function (o) { return overlapArea(r,o) <= overlapArea(d.startRect,o)+.5; });
        }
        if (legal(target)) return target;
        var lo=0, hi=1, start=d.startRect, best=start;
        for (var i=0; i<15; ++i) {
            var k=(lo+hi)/2, r={};
            ['x','y','w','h'].forEach(function (key) { r[key]=Math.round(start[key]+(target[key]-start[key])*k); });
            if (legal(r)) { best=r; lo=k; } else hi=k;
        }
        return best;
    }

    function drawResize(d, r) {
        setWidgetSize(d.id, [r.w,r.h]);
        d.widget.style.left = r.x + 'px';
        d.widget.style.top = r.y + 'px';
        d.result = r;
    }

    function beginResize(e, widget, corner) {
        var start = {x:parseFloat(widget.style.left)||0, y:parseFloat(widget.style.top)||0,
            w:widget.offsetWidth, h:widget.offsetHeight};
        dragging = {kind:'resize', widget:widget, id:widget.dataset.id, pointerId:e.pointerId,
            corner:corner, startX:e.clientX, startY:e.clientY, startRect:start, result:start,
            originalSize:savedSize(widget.dataset.id), obs:obstaclesFor(widget.dataset.id), moved:false};
        widget.dataset.resizeCorner = corner;
        widget.classList.add('dtw-resizing','dtw-ready');
        try { widget.setPointerCapture(e.pointerId); } catch (err) {}
    }

    function storeResize(d) {
        var r = d.result, start = d.startRect;
        if (r.w === start.w && r.h === start.h) {
            setWidgetSize(d.id, d.originalSize);
            d.widget.style.left = start.x + 'px'; d.widget.style.top = start.y + 'px';
            return;
        }
        var item = Array.isArray(layout[d.id]) ? layout[d.id].slice(0,2) : [0,0];
        item.push(r.w,r.h); layout[d.id] = item;
        customLayout = true;
        saveLayout(d.id);
    }

    function onPointerDown(e) {
        if (!current.enabled || compactShelf) return;
        if (e.pointerType === 'mouse' && e.button !== 0) return;
        var t = e.target;
        if (!t || !t.closest || dragging) return;
        var widget = t.closest('.widget');
        if (!widget || widget.classList.contains('dtw-ai-expanded')) return;
        var grip = t.closest('.dtw-resize-grip');
        if (grip) {
            e.preventDefault();
            beginResize(e, widget, grip.dataset.corner);
            return;
        }
        if (t.closest('button, textarea, input, select, a, [data-dtw-nodrag]')) return;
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
        if (dragging.kind === 'resize') {
            if (dragging.moved) drawResize(dragging, constrainResize(dragging, resizeRect(dragging, dx, dy)));
            if (e.cancelable) e.preventDefault();
            return;
        }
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
        if (d.kind === 'resize') {
            delete d.widget.dataset.resizeCorner;
            d.widget.classList.remove('dtw-resizing');
            if (e && e.type === 'pointercancel') {
                setWidgetSize(d.id, d.originalSize);
                d.widget.style.left = d.startRect.x + 'px'; d.widget.style.top = d.startRect.y + 'px';
            } else if (d.moved) storeResize(d);
            try { d.widget.releasePointerCapture(d.pointerId); } catch (err) {}
            if (layoutPending) schedulePositions(false);
            return;
        }
        d.widget.classList.remove('dragging', 'dtw-bump');
        d.widget.classList.add('dtw-ready');
        try { d.widget.releasePointerCapture(d.pointerId); } catch (err) {}
        if (d.moved) {
            customLayout = true;
            saveLayout(d.id);
        }
        if (layoutPending) schedulePositions(false);
    }

    function onLayerKeyDown(e) {
        if (!current.enabled || compactShelf) return;
        var t = e.target;
        var grip = t && t.closest && t.closest('.dtw-resize-grip');
        if (grip) {
            var vectors = {ArrowLeft:[-1,0],ArrowRight:[1,0],ArrowUp:[0,-1],ArrowDown:[0,1]};
            var v = vectors[e.key];
            if (!v || dragging) return;
            e.preventDefault();
            var root = grip.closest('.widget'), id = root.dataset.id;
            var start = {x:parseFloat(root.style.left)||0,y:parseFloat(root.style.top)||0,w:root.offsetWidth,h:root.offsetHeight};
            var d = {id:id,widget:root,corner:grip.dataset.corner,startRect:start,result:start,
                originalSize:savedSize(id),obs:obstaclesFor(id)};
            var step = e.shiftKey ? 40 : 12;
            drawResize(d,constrainResize(d,resizeRect(d,v[0]*step,v[1]*step)));
            storeResize(d);
            return;
        }
        if (t && t.closest && t.closest('button, textarea, input, select, [data-dtw-nodrag]')) return;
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
        scheduleSave(id);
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
            focus: 'Таймер фокуса', stopwatch: 'Секундомер', note: 'Заметка', countdown: 'До Нового года',
            ai: 'DeepTiz AI'
        };
        IDS.forEach(function (id) {
            if (els[id] && els[id].root && labels[id]) {
                els[id].root.setAttribute('aria-label', T(labels[id]));
                var label = T('Изменить размер виджета');
                if (label === 'Изменить размер виджета' && !/^ru(?:-|$)/i.test(curLocale())) label = 'Resize widget';
                els[id].root.querySelectorAll('.dtw-resize-grip').forEach(function (grip) {
                    grip.setAttribute('aria-label', label + ' — ' + T(labels[id]));
                    grip.title = label;
                });
            }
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
        if (els.ai) {
            if (els.ai.dtwAiInput) els.ai.dtwAiInput.setAttribute('placeholder', T('Спросите что угодно…'));
            if (els.ai.dtwAiSend) els.ai.dtwAiSend.setAttribute('aria-label', T('Спросить'));
            if (els.ai.dtwAiExpand) { var elbl = T(aiExpanded ? 'Свернуть' : 'Развернуть'); els.ai.dtwAiExpand.setAttribute('aria-label', elbl); els.ai.dtwAiExpand.title = elbl; }
            if (els.ai.dtwAiCopy) { var clbl = T('Скопировать текст'); els.ai.dtwAiCopy.setAttribute('aria-label', clbl); els.ai.dtwAiCopy.title = clbl; var clspan = els.ai.dtwAiCopy.querySelector('.dtw-ai-copy-label'); if (clspan) clspan.textContent = clbl; }
            if (els.ai.dtwAiState) els.ai.dtwAiState.textContent = T(aiStateKey);
            var aiAnswer = els.ai.dtwAiAnswer;
            if (aiAnswer && aiAnswer.classList.contains('dtw-ai-idle'))
                aiAnswer.textContent = T('Спросите что угодно…');
        }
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
        var aiStyle = s.typingStyle || 'rise';
        if (['rise', 'wave', 'pop', 'typewriter', 'glow'].indexOf(aiStyle) < 0) aiStyle = 'rise';
        aiTypingStyle = aiStyle;
        aiTypingEnabled = s.typingAnimation !== false &&
            !(window.matchMedia && window.matchMedia('(prefers-reduced-motion: reduce)').matches);
        if (els.ai && els.ai.dtwAiAnswer) {
            els.ai.dtwAiAnswer.dataset.typingStyle = aiStyle;
            els.ai.dtwAiAnswer.classList.toggle('dtw-ai-animate', aiTypingEnabled);
        }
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
        syncAiInputMetrics(false);
        if (!dragging) applyPositions();
    }

    function configure(s, ui) {
        pendingCfg = { s: s, ui: ui };
        bindAiBridge();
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
        canLeaveUnusedStart: function () {
            if (dragging || aiBusy || aiFinalPending || aiAttachBusy || aiAttachmentInfo || aiExpanded ||
                aiTargetText || aiCopyText || (els.ai && els.ai.dtwAiInput && els.ai.dtwAiInput.value.trim())) return false;
            if (els.note && els.note.dtwNote) {
                try { if (els.note.dtwNote.value !== (localStorage.getItem('deeptiz.widget.note') || '')) return false; }
                catch (e) { return false; }
            }
            return !((focusState.running || focusState.remaining !== focusState.total || focusState.done) ||
                     (typeof swState !== 'undefined' && (swState.running || swState.elapsed)) ||
                     (typeof cdState !== 'undefined' && cdState.running));
        },
        applyPositions: function () { if (!dragging) applyPositions(); },
        getLayout: function () { return ownLayout || lastLayoutStr || ''; }
    };
})();
