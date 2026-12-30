/* DeepTiz Browser — плавные живые обои для новой вкладки (Canvas 2D, без внешних библиотек) */
(function () {
    'use strict';
    if (window.LiveWall) return;

    var TAU = Math.PI * 2;
    function clamp(v, a, b) { return v < a ? a : (v > b ? b : v); }
    function lerp(a, b, t) { return a + (b - a) * t; }
    function mulberry32(seed) {
        var a = seed >>> 0;
        return function () {
            a |= 0; a = (a + 0x6D2B79F5) | 0;
            var t = Math.imul(a ^ (a >>> 15), 1 | a);
            t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
            return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
        };
    }
    function rr(r, a, b) { return a + (b - a) * r(); }
    // A scene owns its generated backing surfaces. Release them explicitly
    // when the scene is replaced rather than waiting for renderer GC.
    var sceneSurfaces = [];
    function releaseSurface(c) {
        if (!c) return;
        c.width = 1;
        c.height = 1;
    }
    function releaseScene() {
        releasePendingArt();
        scene = null;
        vignette = null;
        for (var i = 0; i < sceneSurfaces.length; i++) releaseSurface(sceneSurfaces[i]);
        sceneSurfaces = [];
    }
    function makeCanvas(w, h, dpr) {
        var c = document.createElement('canvas');
        c.width = Math.max(1, Math.round(w * dpr));
        c.height = Math.max(1, Math.round(h * dpr));
        sceneSurfaces.push(c);
        return c;
    }
    function makeLayer(w, h, dpr, fn) {
        var c = makeCanvas(w, h, dpr);
        var x = c.getContext('2d');
        x.setTransform(dpr, 0, 0, dpr, 0, 0);
        fn(x, w, h);
        return c;
    }
    function rgba(r, g, b, a) { return 'rgba(' + r + ',' + g + ',' + b + ',' + a + ')'; }
    var pendingArt = null;
    function releasePendingArt() {
        var req = pendingArt;
        pendingArt = null;
        if (!req) return;
        req.cancelled = true;
        if (req.controller) req.controller.abort();
        req.images.forEach(function (img) {
            img.onload = img.onerror = null;
            img.removeAttribute('src');
        });
        req.bitmaps.forEach(function (bitmap) { bitmap.close(); });
        req.images.length = req.bitmaps.length = 0;
    }
    function loadArtwork(name, ready) {
        releasePendingArt();
        var req = {cancelled:false, controller:typeof AbortController === 'function' ? new AbortController() : null, images:[], bitmaps:[]};
        pendingArt = req;
        var paths = {base: '/assets/wallpapers/art-live-' + name + '.svg?wall=selected2'};
        if (name === 'sakura') paths.branch = '/assets/wallpapers/art-live-sakura-branch.svg?wall=selected2';
        var keys = Object.keys(paths), images = {}, left = keys.length, failed = false;
        function loadImage(url) {
            return new Promise(function (resolve, reject) {
                if (req.cancelled) { reject(new Error('cancelled')); return; }
                var img = new Image();
                req.images.push(img);
                img.onload = function () { img.onload = img.onerror = null; resolve(img); };
                img.onerror = function () { img.onload = img.onerror = null; reject(new Error('image decode')); };
                img.src = url;
            });
        }
        async function decode(path) {
            // Read only the explicit local resource. Data images are already
            // allowed by the internal CSP; no blob URL or CSP change needed.
            // Unlike keeping HTMLImageElements with their original URLs, the
            // temporary bitmap has an explicit close() after the static bake.
            var img;
            try {
                var response = await fetch(path, {cache:'no-store', signal:req.controller ? req.controller.signal : undefined});
                if (!response.ok) throw new Error('local art read');
                var blob = await response.blob();
                var data = await new Promise(function(resolve,reject) {
                    var reader = new FileReader();
                    reader.onload = function() { resolve(reader.result); };
                    reader.onerror = reject;
                    reader.readAsDataURL(blob);
                });
                if (req.cancelled) throw new Error('cancelled');
                img = await loadImage(data);
                if (typeof createImageBitmap === 'function') {
                    try {
                        var bitmap = await createImageBitmap(img, {resizeWidth: Math.max(1,Math.round(w*dpr)), resizeHeight: Math.max(1,Math.round(h*dpr)), resizeQuality:'high'});
                        img.removeAttribute('src');
                        if (req.cancelled) { bitmap.close(); throw new Error('cancelled'); }
                        req.bitmaps.push(bitmap);
                        return bitmap;
                    } catch (e) {
                        if (req.cancelled) throw e;
                        // Older engines may not support SVG ImageBitmap conversion;
                        // use the ordinary local image decode without losing artwork.
                        if (img.naturalWidth) return img;
                    }
                } else return img;
            } catch (e) {
                if (req.cancelled) throw e;
            }
            return loadImage(path);
        }
        keys.forEach(function (key) {
            decode(paths[key]).then(function (img) {
                if (req.cancelled) return;
                images[key] = img;
            }).catch(function () { if (!req.cancelled) failed = true; }).finally(function() {
                if (req.cancelled) return;
                if (--left === 0) ready(failed ? null : images);
            });
        });
    }
    function artworkLayer(owner, key, w, h, dpr, fallback) {
        var img = owner._artworks && owner._artworks[key];
        if (!img) return makeLayer(w, h, dpr, fallback);
        return makeLayer(w, h, dpr, function (x) { x.drawImage(img, 0, 0, w, h); });
    }
    function optionalLayer(owner, w, h, dpr, fallback) {
        return owner._newArt ? null : makeLayer(w, h, dpr, fallback);
    }
    // Clip sky-only animated effects to the new silhouette (normalized SVG coordinates).
    function skyClip(ctx, w, h, name) {
        var points = [[0,0],[1920,0],[1920,342],[1890,290],[1780,356],[1715,300],[1610,381],[1500,566],[1412,635],[1280,694],[1184,475],[1050,605],[870,650],[687,551],[680,705],[544,616],[464,448],[373,404],[285,293],[195,255],[95,415],[0,493]];
        ctx.beginPath();
        for (var i = 0; i < points.length; i++) {
            var x = points[i][0] / 1920 * w, y = points[i][1] / 1080 * h;
            if (i) ctx.lineTo(x, y); else ctx.moveTo(x, y);
        }
        ctx.closePath(); ctx.clip();
    }
    function oceanClip(ctx, w, h) {
        var points = [[0,0],[1920,0],[1920,545],[1810,562],[1760,600],[1660,620],[1570,674],[1465,687],[1390,761],[1275,779],[1205,850],[1115,880],[1020,965],[880,1030],[795,1080],[0,1080]];
        ctx.beginPath();
        for (var i = 0; i < points.length; i++) {
            var x=points[i][0]/1920*w, y=points[i][1]/1080*h;
            if (i) ctx.lineTo(x,y); else ctx.moveTo(x,y);
        }
        ctx.closePath(); ctx.clip();
    }




    function drawLayer(ctx, layer, w, h, x, y, alpha) {
        if (!layer) return;
        if (alpha !== undefined && alpha < 1) {
            ctx.save();
            ctx.globalAlpha = (ctx.globalAlpha || 1) * alpha;
            ctx.drawImage(layer, x || 0, y || 0, w, h);
            ctx.restore();
        } else {
            ctx.drawImage(layer, x || 0, y || 0, w, h);
        }
    }

    /* Мягкое облако/дымка как готовый спрайт */
    function makeSoftSprite(size, stops, seed, stretch) {
        var r = mulberry32(seed || 7);
        return makeLayer(size, size, 1, function (ctx, W, H) {
            var n = 16;
            for (var i = 0; i < n; i++) {
                var cx = W * (0.30 + 0.40 * r());
                var cy = H * (0.42 + 0.20 * (r() - 0.5));
                var rad = H * (0.20 + 0.30 * r());
                var g = ctx.createRadialGradient(cx, cy, 0, cx, cy, rad);
                var col = stops[Math.floor(r() * stops.length) % stops.length];
                g.addColorStop(0, rgba(col[0], col[1], col[2], col[3]));
                g.addColorStop(0.55, rgba(col[0], col[1], col[2], col[3] * 0.45));
                g.addColorStop(1, rgba(col[0], col[1], col[2], 0));
                ctx.fillStyle = g;
                ctx.save();
                ctx.translate(cx, cy);
                ctx.scale((stretch || 1.9), 1);
                ctx.beginPath();
                ctx.arc(0, 0, rad, 0, TAU);
                ctx.fill();
                ctx.restore();
            }
            // Плавно погасить спрайт к краям, чтобы облака не имели прямоугольных границ.
            ctx.globalCompositeOperation = 'destination-in';
            var mask = ctx.createRadialGradient(W / 2, H / 2, 0, W / 2, H / 2, W * 0.5);
            mask.addColorStop(0, 'rgba(0,0,0,1)');
            mask.addColorStop(0.52, 'rgba(0,0,0,0.92)');
            mask.addColorStop(0.82, 'rgba(0,0,0,0.34)');
            mask.addColorStop(1, 'rgba(0,0,0,0)');
            ctx.fillStyle = mask;
            ctx.fillRect(0, 0, W, H);
        });
    }

    function makeOrbSprite(size, col, core) {
        return makeLayer(size, size, 1, function (ctx, W, H) {
            var g = ctx.createRadialGradient(W / 2, H / 2, 0, W / 2, H / 2, W / 2);
            g.addColorStop(0, rgba(col[0], col[1], col[2], 1));
            g.addColorStop(core || 0.18, rgba(col[0], col[1], col[2], 0.82));
            g.addColorStop(0.42, rgba(col[0], col[1], col[2], 0.25));
            g.addColorStop(1, rgba(col[0], col[1], col[2], 0));
            ctx.fillStyle = g;
            ctx.fillRect(0, 0, W, H);
        });
    }

    /* Горный хребет: точки + заливка + необязательные снежные шапки */
    function ridgePoints(w, baseY, maxH, seed, n, smoothPeaks) {
        var r = mulberry32(seed);
        var pts = [];
        for (var i = 0; i <= n; i++) {
            var u = i / n;
            var x = -w * 0.06 + u * w * 1.12;
            var env = 0.55 + 0.45 * Math.sin(u * Math.PI * (smoothPeaks ? 1.0 : 2.6) + 0.4);
            var tri = Math.abs((i % 2 === 0) ? 1 : 0.35);
            var height = maxH * (0.25 + 0.75 * r()) * (0.55 + 0.45 * env) * (smoothPeaks ? 1 : 0.75 + 0.25 * tri);
            pts.push({ x: x, y: baseY - height });
        }
        return pts;
    }
    function drawRidge(ctx, pts, w, h, topColor, botColor, baseY) {
        var g = ctx.createLinearGradient(0, baseY - h * 0.5, 0, baseY + h * 0.1);
        g.addColorStop(0, topColor);
        g.addColorStop(1, botColor);
        ctx.fillStyle = g;
        ctx.beginPath();
        ctx.moveTo(pts[0].x, h);
        ctx.lineTo(pts[0].x, pts[0].y);
        for (var i = 1; i < pts.length; i++) ctx.lineTo(pts[i].x, pts[i].y);
        ctx.lineTo(pts[pts.length - 1].x, h);
        ctx.closePath();
        ctx.fill();
    }
    function drawSnowCaps(ctx, pts, snowColor, minHeight, ctxH) {
        for (var i = 1; i < pts.length - 1; i++) {
            var p = pts[i], l = pts[i - 1], r = pts[i + 1];
            if (p.y >= l.y || p.y >= r.y) continue;
            var drop = Math.min(p.y - Math.max(l.y, r.y), ctxH * 0.055);
            if (drop < minHeight) continue;
            var along = 0.42;
            var lx = lerp(p.x, l.x, along), ly = lerp(p.y, l.y, along);
            var rx = lerp(p.x, r.x, along), ry = lerp(p.y, r.y, along);
            var mx = p.x, my = p.y + drop * (0.75 + 0.5 * ((i * 37) % 10) / 10);
            ctx.fillStyle = snowColor;
            ctx.beginPath();
            ctx.moveTo(p.x, p.y);
            ctx.lineTo(rx, ry);
            ctx.quadraticCurveTo(lerp(rx, mx, 0.55), lerp(ry, my, 0.3), mx, my);
            ctx.quadraticCurveTo(lerp(lx, mx, 0.55), lerp(ly, my, 0.25), lx, ly);
            ctx.closePath();
            ctx.fill();
        }
    }

    function skyDetail(ctx, w, h, limit, seed, tint, warm, mode) {
        ctx.save();
        ctx.beginPath(); ctx.rect(0, 0, w, limit); ctx.clip();
        var r = mulberry32(seed), cx = w * (0.25 + 0.53 * r()), cy = limit * (0.53 + 0.2 * r());
        var glow = ctx.createRadialGradient(cx, cy, 0, cx, cy, w * 0.49);
        glow.addColorStop(0, rgba(warm[0], warm[1], warm[2], 0.12));
        glow.addColorStop(0.42, rgba(warm[0], warm[1], warm[2], 0.055));
        glow.addColorStop(1, rgba(warm[0], warm[1], warm[2], 0));
        ctx.fillStyle = glow; ctx.fillRect(0, 0, w, limit);
        // Long, very soft cirrus bands, or slender atmospheric curtains at night.
        for (var i = 0; i < 7; i++) {
            var x = rr(r, -0.22, 0.8) * w, y = rr(r, 0.14, 0.66) * limit;
            var len = rr(r, 0.26, 0.57) * w, dh = rr(r, 0.015, 0.05) * h;
            var g = ctx.createLinearGradient(0, y - dh, 0, y + dh * 1.6);
            g.addColorStop(0, rgba(tint[0], tint[1], tint[2], 0));
            g.addColorStop(0.52, rgba(tint[0], tint[1], tint[2], mode === 'night' ? 0.06 : 0.15));
            g.addColorStop(1, rgba(tint[0], tint[1], tint[2], 0));
            ctx.fillStyle = g; ctx.beginPath();
            ctx.moveTo(x, y); ctx.bezierCurveTo(x + len * 0.23, y - dh, x + len * 0.62, y + dh, x + len, y - dh * 0.3);
            ctx.bezierCurveTo(x + len * 0.65, y + dh * 1.7, x + len * 0.34, y + dh, x, y);
            ctx.fill();
        }
        ctx.restore();
    }

    /* ================================ 1. AURORA ================================ */
    function AuroraScene() {}
    AuroraScene.prototype.init = function (w, h, dpr) {
        this.w = w; this.h = h;
        var horizon = h * (this._newArt ? 740 / 1080 : 0.685);
        this.horizon = horizon;
        var r = mulberry32(0xA01A);
        var self = this;

        this.base = artworkLayer(this, 'base', w, h, dpr, function (ctx) {
            var sky = ctx.createLinearGradient(0, 0, 0, horizon);
            sky.addColorStop(0, '#06111C');
            sky.addColorStop(0.42, '#102636');
            sky.addColorStop(0.78, '#1C4850');
            sky.addColorStop(1, '#355A5C');
            ctx.fillStyle = sky; ctx.fillRect(0, 0, w, horizon);
            skyDetail(ctx, w, h, horizon, 1001, [106, 173, 170], [126, 188, 171], 'night');

            // звёзды
            var sr = mulberry32(0x51A2);
            var count = Math.min(420, Math.floor(w * h / 5200));
            for (var i = 0; i < count; i++) {
                var x = sr() * w, y = sr() * horizon * 0.86;
                var rad = 0.35 + sr() * 1.15;
                var a = 0.18 + sr() * 0.68;
                ctx.fillStyle = 'rgba(' + (196 + Math.floor(sr() * 59)) + ',' + (218 + Math.floor(sr() * 37)) + ',255,' + a.toFixed(2) + ')';
                ctx.beginPath(); ctx.arc(x, y, rad, 0, TAU); ctx.fill();
            }

            // далёкие горы
            var p1 = ridgePoints(w, horizon + h * 0.015, h * 0.24, 0x1122, 30, false);
            drawRidge(ctx, p1, w, h, '#102A3F', '#071625', horizon);
            ctx.strokeStyle = 'rgba(120,205,210,0.16)'; ctx.lineWidth = 1.1;
            ctx.beginPath(); ctx.moveTo(p1[0].x, p1[0].y);
            for (var i = 1; i < p1.length; i++) ctx.lineTo(p1[i].x, p1[i].y);
            ctx.stroke();

            var p2 = ridgePoints(w, horizon + h * 0.03, h * 0.15, 0x3344, 24, false);
            drawRidge(ctx, p2, w, h, '#0A1C2D', '#030B14', horizon);
            ctx.strokeStyle = 'rgba(150,220,225,0.10)'; ctx.lineWidth = 1;
            ctx.beginPath(); ctx.moveTo(p2[0].x, p2[0].y);
            for (var j = 1; j < p2.length; j++) ctx.lineTo(p2[j].x, p2[j].y);
            ctx.stroke();

            // дымка на горизонте
            var mist = ctx.createLinearGradient(0, horizon - h * 0.14, 0, horizon + h * 0.02);
            mist.addColorStop(0, 'rgba(90,190,190,0)');
            mist.addColorStop(0.6, 'rgba(80,185,185,0.12)');
            mist.addColorStop(1, 'rgba(140,235,225,0.20)');
            ctx.fillStyle = mist; ctx.fillRect(0, horizon - h * 0.14, w, h * 0.16);

            // озеро
            var lake = ctx.createLinearGradient(0, horizon, 0, h);
            lake.addColorStop(0, '#0C2C40');
            lake.addColorStop(0.35, '#082235');
            lake.addColorStop(1, '#02070E');
            ctx.fillStyle = lake; ctx.fillRect(0, horizon, w, h - horizon);
            var hz = ctx.createLinearGradient(0, horizon, 0, horizon + h * 0.10);
            hz.addColorStop(0, 'rgba(125,235,220,0.25)');
            hz.addColorStop(1, 'rgba(80,190,200,0)');
            ctx.fillStyle = hz; ctx.fillRect(0, horizon, w, h * 0.10);
        });

        // тёмный передний план — скалы и ели по краям
        this.fg = optionalLayer(this, w, h, dpr, function (ctx) {
            function pine(x, baseY, height, col) {
                ctx.fillStyle = col;
                ctx.fillRect(x - 1.6, baseY - height * 0.95, 3.2, height);
                var tiers = Math.max(5, Math.round(height / 14));
                for (var i = 0; i < tiers; i++) {
                    var t = i / tiers;
                    var y = baseY - height + height * 0.92 * t;
                    var hw = height * 0.17 * (0.35 + 0.75 * t);
                    var th = height * 0.20 * (0.85 + 0.3 * ((i * 7) % 5) / 5);
                    ctx.beginPath();
                    ctx.moveTo(x, y);
                    ctx.quadraticCurveTo(x + hw * 0.45, y + th * 0.65, x + hw, y + th);
                    ctx.quadraticCurveTo(x + hw * 0.35, y + th * 0.82, x + hw * 0.18, y + th * 1.15);
                    ctx.lineTo(x - hw * 0.18, y + th * 1.15);
                    ctx.quadraticCurveTo(x - hw * 0.35, y + th * 0.82, x - hw, y + th);
                    ctx.quadraticCurveTo(x - hw * 0.45, y + th * 0.65, x, y);
                    ctx.fill();
                }
            }
            // левый берег
            ctx.fillStyle = '#02070C';
            ctx.beginPath();
            ctx.moveTo(0, h); ctx.lineTo(0, horizon + h * 0.085);
            ctx.quadraticCurveTo(w * 0.045, horizon + h * 0.075, w * 0.10, horizon + h * 0.135);
            ctx.quadraticCurveTo(w * 0.15, horizon + h * 0.18, w * 0.20, h);
            ctx.closePath(); ctx.fill();
            pine(w * 0.028, horizon + h * 0.10, h * 0.175, '#02070C');
            pine(w * 0.072, horizon + h * 0.125, h * 0.23, '#02070C');
            pine(w * 0.115, horizon + h * 0.16, h * 0.15, '#02070C');
            // правый берег
            ctx.beginPath();
            ctx.moveTo(w, h); ctx.lineTo(w, horizon + h * 0.12);
            ctx.quadraticCurveTo(w * 0.945, horizon + h * 0.10, w * 0.89, horizon + h * 0.17);
            ctx.quadraticCurveTo(w * 0.84, horizon + h * 0.21, w * 0.79, h);
            ctx.closePath(); ctx.fill();
            pine(w * 0.962, horizon + h * 0.14, h * 0.20, '#02070C');
            pine(w * 0.915, horizon + h * 0.17, h * 0.26, '#02070C');
            pine(w * 0.875, horizon + h * 0.20, h * 0.145, '#02070C');
        });

        this.stars = [];
        var sr2 = mulberry32(0x9911);
        for (var i = 0; i < 34; i++) {
            this.stars.push({
                x: sr2() * w, y: sr2() * horizon * 0.72,
                r: 0.8 + sr2() * 1.4, sp: 0.6 + sr2() * 1.6, ph: sr2() * TAU
            });
        }

        this.bands = [
            { color: [82, 255, 188], y: 0.085, h: 0.42, amp: 0.070, k: 1.45, k2: 3.1, sp: 0.150, a2: 0.026, ph: 0.3, alpha: 0.82 },
            { color: [74, 220, 235], y: 0.145, h: 0.36, amp: 0.082, k: 1.05, k2: 2.5, sp: 0.115, a2: 0.030, ph: 2.2, alpha: 0.74 },
            { color: [160, 124, 255], y: 0.060, h: 0.33, amp: 0.055, k: 1.8, k2: 3.8, sp: 0.095, a2: 0.020, ph: 4.4, alpha: 0.46 },
            { color: [108, 255, 160], y: 0.190, h: 0.30, amp: 0.062, k: 1.3, k2: 2.9, sp: 0.170, a2: 0.022, ph: 5.4, alpha: 0.56 },
            { color: [96, 200, 255], y: 0.235, h: 0.24, amp: 0.048, k: 1.65, k2: 3.5, sp: 0.130, a2: 0.018, ph: 1.3, alpha: 0.46 }
        ];

        // отражения на воде
        var refR = mulberry32(0x7777);
        this.reflections = [];
        for (var q = 0; q < 80; q++) {
            this.reflections.push({
                x: rr(refR, 0, w),
                y: horizon + Math.pow(refR(), 1.35) * (h - horizon),
                len: lerp(5, 46, refR()) * (w / 1600 + 0.4),
                th: 0.8 + refR() * 1.3,
                c: q % 3 === 0 ? [155, 255, 235] : [86, 210, 232],
                sp: 0.5 + refR() * 0.9,
                ph: refR() * TAU,
                a: 0.04 + refR() * 0.13
            });
        }
        // мягкие пятна света на воде
        this.glows = [];
        for (var g = 0; g < 6; g++) {
            this.glows.push({
                x: w * (0.10 + g * 0.16),
                y: horizon + h * (0.025 + (g % 3) * 0.045),
                rx: w * (0.16 + 0.06 * (g % 2)),
                ry: h * 0.11,
                ph: g * 1.3,
                c: g % 2 ? [70, 235, 195] : [92, 190, 255],
                a: 0.075 + 0.02 * (g % 3)
            });
        }
        // полосы тумана над водой
        this.fog = makeSoftSprite(256, [[150, 220, 220, 0.22], [110, 195, 205, 0.16], [180, 240, 230, 0.14]], 0x44, 2.6);
        this.fogBanks = [
            { x: w * 0.15, y: horizon - h * 0.015, w: w * 0.55, h: h * 0.11, sp: 4.5, ph: 0.4, a: 0.16 },
            { x: w * 0.72, y: horizon + h * 0.006, w: w * 0.62, h: h * 0.10, sp: -3.2, ph: 2.4, a: 0.12 },
            { x: w * 0.42, y: horizon + h * 0.065, w: w * 0.78, h: h * 0.10, sp: 2.2, ph: 4.0, a: 0.09 }
        ];
        // лёгкая светящаяся пыль/кристаллики над озером
        this.dust = [];
        var dtr = mulberry32(0xD057);
        for (var d = 0; d < 64; d++) {
            this.dust.push({
                x: dtr() * w, y: horizon + Math.pow(dtr(), 1.35) * (h - horizon),
                r: 0.7 + dtr() * 1.7, sp: 0.5 + dtr() * 1.3, ph: dtr() * TAU,
                vx: 2 + dtr() * 8, amp: 6 + dtr() * 16
            });
        }
        this._frame = function (ctx, w2, h2, t) { self.draw(ctx, w2, h2, t); };
    };
    AuroraScene.prototype.draw = function (ctx, w, h, t) {
        var horizon = this.horizon;
        ctx.drawImage(this.base, 0, 0, w, h);
        ctx.save(); if (this._newArt) skyClip(ctx, w, h, 'aurora');

        // мерцание звёзд
        for (var s = 0; s < this.stars.length; s++) {
            var st = this.stars[s];
            var a = 0.35 + 0.55 * (0.5 + 0.5 * Math.sin(t * st.sp + st.ph));
            ctx.fillStyle = 'rgba(225,242,255,' + a.toFixed(3) + ')';
            ctx.beginPath(); ctx.arc(st.x, st.y, st.r, 0, TAU); ctx.fill();
        }

        // полярное сияние
        ctx.save();
        ctx.globalCompositeOperation = 'screen';
        for (var i = 0; i < this.bands.length; i++) {
            var bd = this.bands[i];
            var col = bd.color;
            var phase = bd.ph + t * bd.sp;
            var yBase = h * bd.y;
            var amp = h * bd.amp;
            var topGrad = yBase - amp * 2.2;
            var botGrad = yBase + h * bd.h + amp;
            var grad = ctx.createLinearGradient(0, topGrad, 0, botGrad);
            grad.addColorStop(0, rgba(col[0], col[1], col[2], 0));
            grad.addColorStop(0.22, rgba(col[0], col[1], col[2], 0.09 * bd.alpha));
            grad.addColorStop(0.56, rgba(col[0], col[1], col[2], 0.30 * bd.alpha));
            grad.addColorStop(0.78, rgba(col[0], col[1], col[2], 0.42 * bd.alpha));
            grad.addColorStop(0.93, rgba(col[0], col[1], col[2], 0.14 * bd.alpha));
            grad.addColorStop(1, rgba(col[0], col[1], col[2], 0));

            var steps = 64;
            var x0 = -w * 0.08, x1 = w * 1.08;
            function topAt(x) {
                var u = (x - x0) / (x1 - x0);
                return yBase + amp * Math.sin(u * TAU * bd.k + phase)
                    + amp * 0.42 * Math.sin(u * TAU * bd.k2 - phase * 0.65 + bd.ph);
            }
            function botAt(x) {
                var u = (x - x0) / (x1 - x0);
                var hh = h * bd.h * (0.80 + 0.22 * Math.sin(u * TAU * 1.15 + phase * 0.55 + bd.ph));
                return topAt(x) + hh;
            }
            ctx.beginPath();
            for (var k = 0; k <= steps; k++) {
                var x = lerp(x0, x1, k / steps);
                var y = topAt(x);
                if (k === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y);
            }
            for (var k2 = steps; k2 >= 0; k2--) {
                var xk = lerp(x0, x1, k2 / steps);
                ctx.lineTo(xk, botAt(xk));
            }
            ctx.closePath();
            ctx.fillStyle = grad;
            ctx.fill();

            // мягкие вертикальные складки занавеса (перекрываются без жёстких полос)
            var rayStep = Math.max(8, w / 78);
            for (var rx = x0; rx < x1; rx += rayStep) {
                var flick = Math.pow(0.5 + 0.5 * Math.sin(rx * 0.0125 + t * 0.32 + bd.ph * 1.7), 2);
                var top = topAt(rx), bot = botAt(rx);
                ctx.globalAlpha = (0.035 + 0.075 * flick) * bd.alpha;
                ctx.fillStyle = grad;
                ctx.fillRect(rx - rayStep * 0.25, top, rayStep * 1.55, bot - top);
            }
            ctx.globalAlpha = 1;
        }
        ctx.restore();

        ctx.restore();

        // пятна отражённого света
        ctx.save();
        ctx.globalCompositeOperation = 'screen';
        for (var g = 0; g < this.glows.length; g++) {
            var gl = this.glows[g];
            var gx = gl.x + Math.sin(t * 0.11 + gl.ph) * w * 0.035;
            var gy = gl.y + Math.sin(t * 0.17 + gl.ph * 1.7) * h * 0.006;
            var ga = gl.a * (0.82 + 0.18 * Math.sin(t * 0.23 + gl.ph));
            ctx.save();
            ctx.translate(gx, gy);
            ctx.scale(1, gl.ry / gl.rx);
            var rg = ctx.createRadialGradient(0, 0, 0, 0, 0, gl.rx);
            rg.addColorStop(0, rgba(gl.c[0], gl.c[1], gl.c[2], ga));
            rg.addColorStop(0.55, rgba(gl.c[0], gl.c[1], gl.c[2], ga * 0.45));
            rg.addColorStop(1, rgba(gl.c[0], gl.c[1], gl.c[2], 0));
            ctx.fillStyle = rg;
            ctx.beginPath(); ctx.arc(0, 0, gl.rx, 0, TAU); ctx.fill();
            ctx.restore();
        }
        // блики-рябь на озере
        for (var q = 0; q < this.reflections.length; q++) {
            var rf = this.reflections[q];
            var rx2 = ((rf.x + Math.sin(t * 0.16 + rf.ph) * 16 + w) % w);
            var ra = rf.a * (0.35 + 0.65 * Math.pow(0.5 + 0.5 * Math.sin(t * rf.sp + rf.ph), 1.4));
            ctx.fillStyle = rgba(rf.c[0], rf.c[1], rf.c[2], ra.toFixed(3));
            ctx.fillRect(rx2, rf.y, rf.len, rf.th);
        }
        ctx.restore();

        // туман над водой
        for (var f = 0; f < this.fogBanks.length; f++) {
            var fb = this.fogBanks[f];
            var fx = ((fb.x + t * fb.sp) % (w + fb.w * 1.5));
            if (fx < -fb.w) fx += (w + fb.w * 1.5);
            // мягкое зацикливание
            fx = fb.x + t * fb.sp;
            var span = w + fb.w * 2;
            fx = ((fx + fb.w) % span + span) % span - fb.w;
            ctx.save();
            ctx.globalCompositeOperation = 'screen';
            ctx.globalAlpha = fb.a * (0.85 + 0.15 * Math.sin(t * 0.2 + fb.ph));
            ctx.drawImage(this.fog, fx - fb.w * 0.5, fb.y - fb.h * 0.5, fb.w, fb.h);
            ctx.restore();
        }

        // падающая звезда раз в ~10 секунд
        var acyc = 10.5, ami = Math.floor(t / acyc), amt = t - ami * acyc;
        if (amt < 1.0) {
            var ah = mulberry32((ami + 3) * 7919);
            var af = amt / 1.0;
            var asx = w * (0.12 + ah() * 0.62), asy = h * (0.04 + ah() * 0.15);
            var adx = (ah() < 0.5 ? 1 : -1) * w * 0.10, ady = h * 0.09;
            var ax = asx + adx * af, ay = asy + ady * af;
            var ag = ctx.createLinearGradient(ax, ay, ax - adx * 0.22, ay - ady * 0.22);
            ag.addColorStop(0, 'rgba(220,245,255,' + (Math.sin(Math.PI * af) * 0.85).toFixed(3) + ')');
            ag.addColorStop(1, 'rgba(220,245,255,0)');
            ctx.save();
            ctx.globalCompositeOperation = 'screen';
            ctx.strokeStyle = ag; ctx.lineWidth = 1.6; ctx.lineCap = 'round';
            ctx.beginPath(); ctx.moveTo(ax, ay); ctx.lineTo(ax - adx * 0.22, ay - ady * 0.22); ctx.stroke();
            ctx.restore();
        }
        // пылинки-кристаллики над водой
        ctx.save();
        ctx.globalCompositeOperation = 'screen';
        for (var dp = 0; dp < this.dust.length; dp++) {
            var du = this.dust[dp];
            var dux = (((du.x + t * du.vx) % (w + 40)) + (w + 40)) % (w + 40) - 20;
            var duy = du.y + Math.sin(t * du.sp + du.ph) * du.amp;
            var dua = 0.16 + 0.42 * Math.pow(0.5 + 0.5 * Math.sin(t * du.sp * 1.4 + du.ph), 1.6);
            ctx.fillStyle = 'rgba(178,244,236,' + dua.toFixed(3) + ')';
            ctx.beginPath(); ctx.arc(dux, duy, du.r, 0, TAU); ctx.fill();
        }
        ctx.restore();

        if (this.fg) ctx.drawImage(this.fg, 0, 0, w, h);
    };

    /* =============================== 2. MOUNTAINS ============================== */
    function MountainsScene() {}
    MountainsScene.prototype.init = function (w, h, dpr) {
        this.w = w; this.h = h;
        var horizon = h * 0.70;
        this.horizon = horizon;
        var moonX = w * 0.72, moonY = h * 0.215;
        this.moonX = moonX; this.moonY = moonY;
        this.moonR = h * 0.050;

        this.sky = makeLayer(w, h, dpr, function (ctx) {
            var sky = ctx.createLinearGradient(0, 0, 0, horizon);
            sky.addColorStop(0, '#040815');
            sky.addColorStop(0.42, '#0C1730');
            sky.addColorStop(0.76, '#1E2C52');
            sky.addColorStop(1, '#4A4068');
            ctx.fillStyle = sky; ctx.fillRect(0, 0, w, h);
            // тёплый закатный остаток у горизонта
            var warm = ctx.createRadialGradient(w * 0.36, horizon, 0, w * 0.36, horizon, w * 0.55);
            warm.addColorStop(0, 'rgba(255,180,150,0.16)');
            warm.addColorStop(0.4, 'rgba(200,130,160,0.08)');
            warm.addColorStop(1, 'rgba(120,110,180,0)');
            ctx.fillStyle = warm; ctx.fillRect(0, horizon - h * 0.35, w, h * 0.4);
            var sr = mulberry32(0x1357);
            var count = Math.min(460, Math.floor(w * h / 4400));
            for (var i = 0; i < count; i++) {
                var x = sr() * w, y = sr() * horizon * 0.82;
                var rad = 0.35 + sr() * 1.25;
                var a = 0.2 + sr() * 0.7;
                ctx.fillStyle = 'rgba(' + (205 + Math.floor(sr() * 50)) + ',' + (220 + Math.floor(sr() * 30)) + ',255,' + a.toFixed(2) + ')';
                ctx.beginPath(); ctx.arc(x, y, rad, 0, TAU); ctx.fill();
            }
        });

        // Луна
        var moonSize = 256;
        this.moon = makeLayer(moonSize, moonSize, 1, function (ctx, W, H) {
            var cx = W / 2, cy = H / 2, R = W * 0.36;
            var disc = ctx.createRadialGradient(cx - R * 0.28, cy - R * 0.30, R * 0.08, cx, cy, R);
            disc.addColorStop(0, '#FBFDFF');
            disc.addColorStop(0.55, '#E4ECFF');
            disc.addColorStop(1, '#B4C4E8');
            ctx.fillStyle = disc;
            ctx.beginPath(); ctx.arc(cx, cy, R, 0, TAU); ctx.fill();
            ctx.save();
            ctx.beginPath(); ctx.arc(cx, cy, R, 0, TAU); ctx.clip();
            var cr = mulberry32(0x3013);
            for (var i = 0; i < 12; i++) {
                var ax = cx + rr(cr, -0.72, 0.72) * R;
                var ay = cy + rr(cr, -0.72, 0.72) * R;
                var ar = R * rr(cr, 0.07, 0.21);
                var cg = ctx.createRadialGradient(ax - ar * 0.25, ay - ar * 0.25, 0, ax, ay, ar);
                cg.addColorStop(0, 'rgba(118,138,186,0.34)');
                cg.addColorStop(0.7, 'rgba(130,150,198,0.20)');
                cg.addColorStop(1, 'rgba(140,160,205,0)');
                ctx.fillStyle = cg;
                ctx.beginPath(); ctx.arc(ax, ay, ar, 0, TAU); ctx.fill();
            }
            ctx.restore();
        });

        // Горы: три слоя с прозрачным фоном
        var mkMount = function (seed, baseY, maxH, n, topC, botC, snow, snowMin) {
            return makeLayer(w, h, dpr, function (ctx) {
                var pts = ridgePoints(w, baseY, maxH, seed, n, false);
                // немного сгладим зубцы, чтобы горы выглядели естественнее
                drawRidge(ctx, pts, w, h, topC, botC, baseY);
                // лунный контровой свет по гребню
                ctx.strokeStyle = 'rgba(200,218,255,0.18)';
                ctx.lineWidth = 1.2;
                ctx.beginPath(); ctx.moveTo(pts[0].x, pts[0].y);
                for (var i = 1; i < pts.length; i++) ctx.lineTo(pts[i].x, pts[i].y);
                ctx.stroke();
                if (snow) {
                    // снег на освещённых вершинах
                    drawSnowCaps(ctx, pts, snow, snowMin, h);
                }
            });
        };
        this.m1 = mkMount(0x2111, horizon + h * 0.01, h * 0.30, 22, '#2B3C66', '#16233F', 'rgba(205,222,255,0.62)', h * 0.018);
        this.m2 = mkMount(0x3222, horizon + h * 0.035, h * 0.215, 18, '#1B2A4B', '#0C162B', 'rgba(210,226,255,0.72)', h * 0.012);
        this.m3 = mkMount(0x4333, horizon + h * 0.075, h * 0.125, 16, '#0D1628', '#050A14', null, 0);

        // Озеро / долина
        this.lake = makeLayer(w, h, dpr, function (ctx) {
            var g = ctx.createLinearGradient(0, horizon, 0, h);
            g.addColorStop(0, '#243658');
            g.addColorStop(0.25, '#162644');
            g.addColorStop(0.65, '#0A1428');
            g.addColorStop(1, '#03070F');
            ctx.fillStyle = g; ctx.fillRect(0, horizon, w, h - horizon);
            // светлая кромка у берега
            var edge = ctx.createLinearGradient(0, horizon, 0, horizon + h * 0.05);
            edge.addColorStop(0, 'rgba(196,214,255,0.22)');
            edge.addColorStop(1, 'rgba(196,214,255,0)');
            ctx.fillStyle = edge; ctx.fillRect(0, horizon, w, h * 0.05);
        });

        // тёмный передний план
        this.fg = makeLayer(w, h, dpr, function (ctx) {
            ctx.fillStyle = '#03060C';
            ctx.beginPath();
            ctx.moveTo(0, h);
            ctx.lineTo(0, h * 0.88);
            ctx.quadraticCurveTo(w * 0.08, h * 0.855, w * 0.19, h * 0.915);
            ctx.quadraticCurveTo(w * 0.27, h * 0.955, w * 0.36, h);
            ctx.closePath(); ctx.fill();
            ctx.beginPath();
            ctx.moveTo(w, h);
            ctx.lineTo(w, h * 0.865);
            ctx.quadraticCurveTo(w * 0.91, h * 0.85, w * 0.83, h * 0.92);
            ctx.quadraticCurveTo(w * 0.76, h * 0.965, w * 0.68, h);
            ctx.closePath(); ctx.fill();
            // маленькие ели на переднем плане
            function pine(x, baseY, height) {
                ctx.fillStyle = '#03060C';
                ctx.fillRect(x - 1.5, baseY - height * 0.9, 3, height);
                var tiers = 7;
                for (var i = 0; i < tiers; i++) {
                    var tt = i / tiers;
                    var y = baseY - height + height * 0.9 * tt;
                    var hw = height * 0.18 * (0.35 + 0.7 * tt);
                    var th = height * 0.21 * (0.85 + 0.3 * ((i * 3) % 4) / 4);
                    ctx.beginPath();
                    ctx.moveTo(x, y);
                    ctx.lineTo(x + hw, y + th);
                    ctx.lineTo(x + hw * 0.2, y + th * 1.1);
                    ctx.lineTo(x - hw * 0.2, y + th * 1.1);
                    ctx.lineTo(x - hw, y + th);
                    ctx.closePath(); ctx.fill();
                }
            }
            pine(w * 0.045, h * 0.89, h * 0.16);
            pine(w * 0.095, h * 0.905, h * 0.12);
            pine(w * 0.955, h * 0.875, h * 0.17);
            pine(w * 0.905, h * 0.9, h * 0.11);
        });

        // облака (лунные, полупрозрачные)
        this.cloudA = makeSoftSprite(256, [[196, 208, 238, 0.20], [160, 176, 220, 0.14], [222, 230, 250, 0.16]], 0x8811, 2.8);
        var cr = mulberry32(0x5161);
        this.clouds = [];
        for (var i = 0; i < 7; i++) {
            this.clouds.push({
                x: rr(cr, -0.1, 1.2) * w,
                y: rr(cr, 0.10, 0.52) * h,
                scale: rr(cr, 0.55, 1.15),
                sp: rr(cr, 3.5, 9.0),
                ph: rr(cr, 0, TAU),
                a: rr(cr, 0.45, 0.85)
            });
        }

        // звёзды для мерцания
        this.stars = [];
        var sr = mulberry32(0x8842);
        for (var k = 0; k < 30; k++) {
            this.stars.push({ x: sr() * w, y: sr() * horizon * 0.7, r: 0.8 + sr() * 1.2, sp: 0.5 + sr() * 1.5, ph: sr() * TAU });
        }
        // блики луны на воде
        this.glints = [];
        var gr = mulberry32(0x7412);
        for (var q = 0; q < 54; q++) {
            var yy = horizon + Math.pow(gr(), 1.25) * (h - horizon);
            var spread = (10 + (yy - horizon) * 0.26) * (w / 1600 + 0.5);
            this.glints.push({
                x: moonX + rr(gr, -1, 1) * spread,
                y: yy,
                len: rr(gr, 4, 26) * (0.6 + (yy - horizon) / (h - horizon) * 0.9),
                th: 0.8 + gr() * 1.2,
                sp: 0.6 + gr() * 1.3,
                ph: gr() * TAU,
                a: rr(gr, 0.10, 0.40)
            });
        }
        // туманные полосы
        this.mistSprite = makeSoftSprite(256, [[200, 218, 245, 0.22], [160, 185, 225, 0.16], [235, 240, 255, 0.12]], 0x5621, 3.0);
        this.mist = [
            { x: w * 0.12, y: horizon - h * 0.005, w: w * 0.62, h: h * 0.09, sp: 5.5, ph: 0.2, a: 0.25 },
            { x: w * 0.64, y: horizon + h * 0.025, w: w * 0.72, h: h * 0.10, sp: -3.8, ph: 2.0, a: 0.18 },
            { x: w * 0.35, y: horizon + h * 0.105, w: w * 0.85, h: h * 0.11, sp: 2.6, ph: 4.1, a: 0.12 }
        ];
        // искры на снегу
        this.sparkles = [];
        var spr = mulberry32(0x9137);
        for (var z = 0; z < 36; z++) {
            this.sparkles.push({ x: spr() * w, y: horizon - h * rr(spr, 0.02, 0.28), r: 0.6 + spr() * 1.1, sp: 1.0 + spr() * 2.2, ph: spr() * TAU });
        }
        // медленный снегопад
        this.snow = [];
        var snr = mulberry32(0x51F0);
        for (var q2 = 0; q2 < 90; q2++) {
            this.snow.push({
                x: snr() * w, y: snr() * h,
                r: 0.7 + snr() * 1.8,
                vy: 8 + snr() * 20, vx: -6 + snr() * 12,
                sw: 0.4 + snr() * 1.1, amp: 6 + snr() * 20, ph: snr() * TAU,
                a: 0.25 + snr() * 0.55
            });
        }
        this._frame = function (ctx, w2, h2, t) { this.draw(ctx, w2, h2, t); }.bind(this);
    };
    MountainsScene.prototype.draw = function (ctx, w, h, t) {
        var horizon = this.horizon, mx = this.moonX, my = this.moonY, R = this.moonR;
        ctx.drawImage(this.sky, 0, 0, w, h);

        // звёзды
        for (var s = 0; s < this.stars.length; s++) {
            var st = this.stars[s];
            var a = 0.3 + 0.6 * (0.5 + 0.5 * Math.sin(t * st.sp + st.ph));
            ctx.fillStyle = 'rgba(230,240,255,' + a.toFixed(3) + ')';
            ctx.beginPath(); ctx.arc(st.x, st.y, st.r, 0, TAU); ctx.fill();
        }

        // гало и луна
        ctx.save();
        ctx.globalCompositeOperation = 'screen';
        var pulse = 1 + 0.04 * Math.sin(t * 0.25);
        var halo = ctx.createRadialGradient(mx, my, R * 0.5, mx, my, R * 9.5 * pulse);
        halo.addColorStop(0, 'rgba(170,198,255,0.22)');
        halo.addColorStop(0.28, 'rgba(130,164,240,0.12)');
        halo.addColorStop(0.62, 'rgba(90,120,210,0.045)');
        halo.addColorStop(1, 'rgba(60,90,180,0)');
        ctx.fillStyle = halo;
        ctx.fillRect(mx - R * 10, my - R * 10, R * 20, R * 20);
        ctx.restore();
        ctx.drawImage(this.moon, mx - R * 1.42, my - R * 1.42, R * 2.84, R * 2.84);

        // медленные облака
        for (var c = 0; c < this.clouds.length; c++) {
            var cl = this.clouds[c];
            var span = w * 1.55;
            var cx = (((cl.x + t * cl.sp) % span) + span) % span - w * 0.27;
            var cw = w * 0.42 * cl.scale, ch = h * 0.15 * cl.scale;
            ctx.save();
            ctx.globalAlpha = cl.a * (0.85 + 0.15 * Math.sin(t * 0.12 + cl.ph));
            ctx.drawImage(this.cloudA, cx - cw * 0.5, cl.y - ch * 0.5, cw, ch);
            ctx.restore();
        }

        ctx.drawImage(this.m1, 0, 0, w, h);
        ctx.drawImage(this.m2, 0, 0, w, h);
        ctx.drawImage(this.m3, 0, 0, w, h);

        // искры на снегу
        ctx.save();
        ctx.globalCompositeOperation = 'screen';
        for (var q = 0; q < this.sparkles.length; q++) {
            var sp = this.sparkles[q];
            var sa = Math.pow(0.5 + 0.5 * Math.sin(t * sp.sp + sp.ph), 5) * 0.65;
            if (sa < 0.05) continue;
            ctx.fillStyle = 'rgba(220,235,255,' + sa.toFixed(3) + ')';
            ctx.beginPath(); ctx.arc(sp.x, sp.y, sp.r, 0, TAU); ctx.fill();
        }
        ctx.restore();

        // туман в долине
        for (var m = 0; m < this.mist.length; m++) {
            var mm = this.mist[m];
            var span2 = w + mm.w * 2;
            var mxs = (((mm.x + t * mm.sp + mm.w) % span2) + span2) % span2 - mm.w;
            ctx.save();
            ctx.globalCompositeOperation = 'screen';
            ctx.globalAlpha = mm.a * (0.82 + 0.18 * Math.sin(t * 0.19 + mm.ph));
            ctx.drawImage(this.mistSprite, mxs - mm.w * 0.5, mm.y - mm.h * 0.5, mm.w, mm.h);
            ctx.restore();
        }

        // озеро и лунная дорожка
        ctx.drawImage(this.lake, 0, 0, w, h);
        ctx.save();
        ctx.globalCompositeOperation = 'screen';
        var reflectGlow = ctx.createRadialGradient(mx, horizon + h * 0.02, 0, mx, horizon + h * 0.02, w * 0.22);
        reflectGlow.addColorStop(0, 'rgba(180,205,255,0.16)');
        reflectGlow.addColorStop(0.5, 'rgba(130,165,235,0.06)');
        reflectGlow.addColorStop(1, 'rgba(100,140,220,0)');
        ctx.fillStyle = reflectGlow;
        ctx.fillRect(0, horizon, w, h - horizon);
        for (var g = 0; g < this.glints.length; g++) {
            var gl = this.glints[g];
            var ga = gl.a * (0.35 + 0.65 * Math.pow(0.5 + 0.5 * Math.sin(t * gl.sp + gl.ph), 1.5));
            ctx.fillStyle = 'rgba(212,228,255,' + ga.toFixed(3) + ')';
            ctx.fillRect(gl.x + Math.sin(t * 0.35 + gl.ph) * 3, gl.y, gl.len, gl.th);
        }
        ctx.restore();

        // падающая звезда
        var mcyc = 12.0, mmi = Math.floor(t / mcyc), mmt = t - mmi * mcyc;
        if (mmt < 0.95) {
            var mh = mulberry32((mmi + 9) * 6131);
            var mf = mmt / 0.95;
            var msx = w * (0.10 + mh() * 0.55), msy = h * (0.035 + mh() * 0.16);
            var mdx = (mh() < 0.5 ? 1 : -1) * w * 0.085, mdy = h * 0.085;
            var mxp = msx + mdx * mf, myp = msy + mdy * mf;
            var mg = ctx.createLinearGradient(mxp, myp, mxp - mdx * 0.25, myp - mdy * 0.25);
            mg.addColorStop(0, 'rgba(230,242,255,' + (Math.sin(Math.PI * mf) * 0.85).toFixed(3) + ')');
            mg.addColorStop(1, 'rgba(230,242,255,0)');
            ctx.save();
            ctx.globalCompositeOperation = 'screen';
            ctx.strokeStyle = mg; ctx.lineWidth = 1.5; ctx.lineCap = 'round';
            ctx.beginPath(); ctx.moveTo(mxp, myp); ctx.lineTo(mxp - mdx * 0.25, myp - mdy * 0.25); ctx.stroke();
            ctx.restore();
        }
        ctx.drawImage(this.fg, 0, 0, w, h);
        // снежинки на переднем плане
        ctx.save();
        for (var sn = 0; sn < this.snow.length; sn++) {
            var sp2 = this.snow[sn];
            var sx = (((sp2.x + t * sp2.vx + Math.sin(t * sp2.sw + sp2.ph) * sp2.amp) % (w + 30)) + (w + 30)) % (w + 30) - 15;
            var sy = (((sp2.y + t * sp2.vy) % (h + 20)) + (h + 20)) % (h + 20) - 10;
            var sa = sp2.a * (0.7 + 0.3 * Math.sin(t * sp2.sw * 1.6 + sp2.ph));
            ctx.fillStyle = 'rgba(226,238,255,' + sa.toFixed(3) + ')';
            ctx.beginPath(); ctx.arc(sx, sy, sp2.r, 0, TAU); ctx.fill();
        }
        ctx.restore();
    };

    /* ================================ 3. FOREST ================================ */
    function ForestScene() {}
    ForestScene.prototype.init = function (w, h, dpr) {
        this.w = w; this.h = h;
        var horizon = h * 0.66;
        this.horizon = horizon;

        function pine(ctx, x, baseY, height, color, seed) {
            var r = mulberry32(seed);
            ctx.fillStyle = color;
            var trunkW = Math.max(1.8, height * 0.032);
            ctx.fillRect(x - trunkW / 2, baseY - height * 0.98, trunkW, height * 0.98);
            var tiers = 9 + Math.floor(r() * 5);
            var maxW = height * 0.185;
            for (var i = 0; i < tiers; i++) {
                var tt = i / (tiers - 1);
                var y = baseY - height * 0.95 + height * 0.88 * tt;
                var hw = maxW * (0.12 + 0.88 * tt) * (0.78 + r() * 0.34);
                var th = height * 0.125 * (0.82 + r() * 0.35);
                var skew = (r() - 0.5) * hw * 0.18;
                ctx.beginPath();
                ctx.moveTo(x, y - th * 0.25);
                ctx.quadraticCurveTo(x + hw * 0.48, y + th * 0.18, x + hw + skew, y + th);
                ctx.quadraticCurveTo(x + hw * 0.46, y + th * 0.70, x + hw * 0.12, y + th * 1.25);
                ctx.lineTo(x - hw * 0.12, y + th * 1.25);
                ctx.quadraticCurveTo(x - hw * 0.46, y + th * 0.70, x - hw + skew, y + th);
                ctx.quadraticCurveTo(x - hw * 0.48, y + th * 0.18, x, y - th * 0.25);
                ctx.fill();
            }
        }

        this.sky = makeLayer(w, h, dpr, function (ctx) {
            var g = ctx.createLinearGradient(0, 0, 0, h);
            g.addColorStop(0, '#081318');
            g.addColorStop(0.34, '#15292C');
            g.addColorStop(0.60, '#3A4F47');
            g.addColorStop(0.72, '#4D5D4E');
            g.addColorStop(1, '#0A1414');
            ctx.fillStyle = g; ctx.fillRect(0, 0, w, h);
            // тёплое утреннее свечение в глубине леса
            var glow = ctx.createRadialGradient(w * 0.58, h * 0.44, 0, w * 0.58, h * 0.44, w * 0.42);
            glow.addColorStop(0, 'rgba(255,225,170,0.42)');
            glow.addColorStop(0.32, 'rgba(210,190,135,0.20)');
            glow.addColorStop(0.7, 'rgba(120,145,120,0.06)');
            glow.addColorStop(1, 'rgba(90,110,100,0)');
            ctx.fillStyle = glow; ctx.fillRect(0, 0, w, h);
        });

        // дальние деревья
        this.farTrees = makeLayer(w, h, dpr, function (ctx) {
            var r = mulberry32(0xF101);
            for (var i = 0; i < 40; i++) {
                var x = rr(r, -0.02, 1.02) * w;
                var hh = rr(r, 0.16, 0.27) * h;
                pine(ctx, x, horizon + h * 0.055, hh, 'rgba(30,55,53,' + rr(r, 0.30, 0.60).toFixed(2) + ')', 1000 + i);
            }
        });
        this.midTrees = makeLayer(w, h, dpr, function (ctx) {
            var r = mulberry32(0xF202);
            for (var i = 0; i < 26; i++) {
                var x = rr(r, -0.04, 1.04) * w;
                var hh = rr(r, 0.25, 0.41) * h;
                pine(ctx, x, horizon + h * 0.145, hh, 'rgba(15,33,34,' + rr(r, 0.70, 0.94).toFixed(2) + ')', 2000 + i);
            }
            // тёмная лесная подстилка
            var g = ctx.createLinearGradient(0, horizon + h * 0.12, 0, h);
            g.addColorStop(0, 'rgba(10,24,23,0)');
            g.addColorStop(0.45, 'rgba(8,20,20,0.84)');
            g.addColorStop(1, '#050D0D');
            ctx.fillStyle = g; ctx.fillRect(0, horizon + h * 0.10, w, h);
        });
        this.nearTrees = makeLayer(w, h, dpr, function (ctx) {
            var r = mulberry32(0xF303);
            for (var i = 0; i < 7; i++) {
                var x = ((i + 0.35 + rr(r, -0.25, 0.25)) / 7) * w;
                var hh = rr(r, 0.42, 0.62) * h;
                pine(ctx, x, h + h * 0.02, hh, 'rgba(4,10,11,' + rr(r, 0.92, 1).toFixed(2) + ')', 3000 + i);
            }
        });
        // передний план: папоротники и трава
        this.fg = makeLayer(w, h, dpr, function (ctx) {
            ctx.strokeStyle = '#020707';
            ctx.fillStyle = '#020707';
            function fern(x, baseY, len, dir, seed) {
                var r = mulberry32(seed);
                ctx.lineWidth = Math.max(1.2, len * 0.026);
                ctx.beginPath();
                ctx.moveTo(x, baseY);
                ctx.quadraticCurveTo(x + dir * len * 0.45, baseY - len * 0.8, x + dir * len, baseY - len * 0.9);
                ctx.stroke();
                for (var i = 1; i <= 7; i++) {
                    var tt = i / 8;
                    var px = x + dir * len * (0.45 * tt + 0.55 * tt * tt);
                    var py = baseY - len * (0.95 * tt - 0.12 * tt * tt) * 0.93;
                    var ll = len * 0.26 * (1 - tt * 0.65);
                    ctx.beginPath();
                    ctx.moveTo(px, py);
                    ctx.quadraticCurveTo(px + dir * ll * 0.55, py - ll * 0.25, px + dir * ll * 0.85, py - ll * 0.80);
                    ctx.quadraticCurveTo(px + dir * ll * 0.35, py - ll * 0.55, px, py);
                    ctx.fill();
                    ctx.beginPath();
                    ctx.moveTo(px, py);
                    ctx.quadraticCurveTo(px + dir * ll * 0.5, py + ll * 0.22, px + dir * ll * 0.78, py - ll * 0.02);
                    ctx.quadraticCurveTo(px + dir * ll * 0.38, py - ll * 0.05, px, py);
                    ctx.fill();
                }
            }
            fern(w * 0.015, h + 6, h * 0.20, 1, 71);
            fern(w * 0.075, h + 4, h * 0.16, 1, 72);
            fern(w * 0.985, h + 6, h * 0.21, -1, 73);
            fern(w * 0.92, h + 4, h * 0.15, -1, 74);
            var gr = mulberry32(99);
            for (var i = 0; i < 80; i++) {
                var gx = gr() * w;
                var gh = rr(gr, 0.025, 0.06) * h;
                var bend = rr(gr, -0.3, 0.3) * gh;
                ctx.lineWidth = 2;
                ctx.beginPath(); ctx.moveTo(gx, h);
                ctx.quadraticCurveTo(gx + bend * 0.4, h - gh * 0.6, gx + bend, h - gh);
                ctx.stroke();
            }
        });

        // туманные банки
        this.fogSprite = makeSoftSprite(256, [[188, 212, 205, 0.26], [142, 170, 164, 0.18], [216, 228, 208, 0.18]], 0x991, 2.6);
        var fr = mulberry32(0x4242);
        this.fogBanks = [];
        for (var i = 0; i < 9; i++) {
            this.fogBanks.push({
                x: rr(fr, -0.1, 1.1) * w,
                y: rr(fr, 0.50, 0.82) * h,
                w: rr(fr, 0.42, 0.85) * w,
                h: rr(fr, 0.07, 0.16) * h,
                sp: rr(fr, -8, 12) * (w / 1600 + 0.35),
                ph: rr(fr, 0, TAU),
                a: rr(fr, 0.18, 0.42)
            });
        }
        // солнечные лучи
        this.lightRays = makeLayer(w, h, 1, function (ctx) {
            var rays = [
                { x: w * 0.56, spread: 0.12, wd: 0.10, a: 0.20 },
                { x: w * 0.61, spread: 0.20, wd: 0.07, a: 0.15 },
                { x: w * 0.50, spread: 0.06, wd: 0.055, a: 0.13 }
            ];
            ctx.globalCompositeOperation = 'lighter';
            for (var i = 0; i < rays.length; i++) {
                var r = rays[i];
                var g = ctx.createLinearGradient(w * 0.58, 0, w * 0.48, h);
                g.addColorStop(0, 'rgba(255,236,190,0)');
                g.addColorStop(0.16, 'rgba(255,236,190,' + r.a + ')');
                g.addColorStop(0.72, 'rgba(255,236,190,' + (r.a * 0.35) + ')');
                g.addColorStop(1, 'rgba(255,236,190,0)');
                ctx.fillStyle = g;
                ctx.beginPath();
                ctx.moveTo(w * r.x, 0);
                ctx.lineTo(w * (r.x + r.spread), h);
                ctx.lineTo(w * (r.x + r.spread - r.wd), h);
                ctx.lineTo(w * (r.x - r.wd * 0.3), 0);
                ctx.closePath(); ctx.fill();
            }
        });
        // светлячки
        this.firefly = makeOrbSprite(64, [214, 255, 156]);
        var ff = mulberry32(0xFE01);
        this.fireflies = [];
        for (var f = 0; f < 26; f++) {
            this.fireflies.push({
                x: rr(ff, 0.05, 0.95) * w,
                y: rr(ff, 0.45, 0.92) * h,
                r: rr(ff, 1.8, 4.6) * (w / 1600 + 0.35),
                ax: rr(ff, 0.5, 2.2) * 20,
                ay: rr(ff, 0.4, 1.6) * 14,
                sx: rr(ff, 0.20, 0.5),
                sy: rr(ff, 0.25, 0.6),
                ph: rr(ff, 0, TAU),
                bp: rr(ff, 0.8, 2.0)
            });
        }
        // падающие листья и золотистая пыльца в лучах
        this.leaves = [];
        var lr = mulberry32(0x1EAF);
        for (var li = 0; li < 26; li++) {
            this.leaves.push({
                x: lr() * w, y: lr() * h,
                size: 5 + lr() * 7,
                vy: 16 + lr() * 28, vx: -8 + lr() * 16,
                sw: 0.5 + lr() * 1.4, amp: 14 + lr() * 34, ph: lr() * TAU,
                rot: lr() * TAU, vr: -1.2 + lr() * 2.4,
                a: 0.42 + lr() * 0.4,
                col: lr() < 0.45 ? [196, 158, 78] : (lr() < 0.7 ? [156, 132, 74] : [122, 148, 86])
            });
        }
        this.motes = [];
        var mr = mulberry32(0x9075);
        for (var mi2 = 0; mi2 < 52; mi2++) {
            this.motes.push({
                x: mr() * w, y: rr(mr, 0.34, 0.86) * h,
                r: 1.2 + mr() * 2.6,
                vx: 4 + mr() * 10, vy: -3 - mr() * 7,
                amp: 8 + mr() * 20, sw: 0.3 + mr() * 0.8, ph: mr() * TAU,
                a: 0.22 + mr() * 0.42
            });
        }
        this._frame = function (ctx, w2, h2, t) { this.draw(ctx, w2, h2, t); }.bind(this);
    };
    ForestScene.prototype.draw = function (ctx, w, h, t) {
        ctx.drawImage(this.sky, 0, 0, w, h);

        ctx.drawImage(this.farTrees, 0, 0, w, h);

        // дальний туман
        this._drawFog(ctx, w, h, t, 0, 3, 0.72);
        ctx.drawImage(this.midTrees, 0, 0, w, h);
        // солнечные лучи между средними и ближними деревьями
        ctx.save();
        ctx.globalAlpha = 0.58 + 0.16 * Math.sin(t * 0.28);
        ctx.globalCompositeOperation = 'screen';
        ctx.drawImage(this.lightRays, 0, 0, w, h);
        ctx.restore();
        this._drawFog(ctx, w, h, t, 3, 6, 0.9);
        ctx.drawImage(this.nearTrees, 0, 0, w, h);
        this._drawFog(ctx, w, h, t, 6, 9, 0.75);

        // светлячки
        ctx.save();
        ctx.globalCompositeOperation = 'lighter';
        for (var i = 0; i < this.fireflies.length; i++) {
            var f = this.fireflies[i];
            var fx = f.x + Math.sin(t * f.sx + f.ph) * f.ax + Math.sin(t * f.sx * 0.43 + f.ph * 2) * f.ax * 0.6;
            var fy = f.y + Math.cos(t * f.sy + f.ph * 1.4) * f.ay;
            var pulse = 0.25 + 0.75 * Math.pow(0.5 + 0.5 * Math.sin(t * f.bp + f.ph), 2.2);
            ctx.globalAlpha = pulse;
            var sz = f.r * 6;
            ctx.drawImage(this.firefly, fx - sz / 2, fy - sz / 2, sz, sz);
        }
        ctx.restore();

        // золотистая пыльца в солнечных лучах
        ctx.save();
        ctx.globalCompositeOperation = 'screen';
        for (var mi = 0; mi < this.motes.length; mi++) {
            var mo = this.motes[mi];
            var mx2 = (((mo.x + t * mo.vx + Math.sin(t * mo.sw + mo.ph) * mo.amp) % (w + 50)) + (w + 50)) % (w + 50) - 25;
            var my2 = (((mo.y + t * mo.vy + Math.cos(t * mo.sw * 0.8 + mo.ph) * mo.amp * 0.5) % (h + 40)) + (h + 40)) % (h + 40) - 20;
            var ma = mo.a * (0.45 + 0.55 * Math.sin(t * mo.sw * 1.4 + mo.ph));
            ctx.fillStyle = 'rgba(255,236,180,' + Math.max(0, ma).toFixed(3) + ')';
            ctx.beginPath(); ctx.arc(mx2, my2, mo.r, 0, TAU); ctx.fill();
        }
        ctx.restore();
        // медленно падающие листья
        for (var li2 = 0; li2 < this.leaves.length; li2++) {
            var lf = this.leaves[li2];
            var lx = (((lf.x + t * lf.vx + Math.sin(t * lf.sw + lf.ph) * lf.amp) % (w + 80)) + (w + 80)) % (w + 80) - 40;
            var ly = (((lf.y + t * lf.vy) % (h + 40)) + (h + 40)) % (h + 40) - 20;
            var lrot = lf.rot + t * lf.vr;
            var flip = 0.45 + 0.55 * Math.abs(Math.cos(t * lf.sw * 1.3 + lf.ph));
            ctx.save();
            ctx.globalAlpha = lf.a;
            ctx.translate(lx, ly);
            ctx.rotate(lrot);
            ctx.scale(flip, 1);
            ctx.fillStyle = 'rgb(' + lf.col[0] + ',' + lf.col[1] + ',' + lf.col[2] + ')';
            ctx.beginPath();
            ctx.moveTo(-lf.size, 0);
            ctx.quadraticCurveTo(0, -lf.size * 0.62, lf.size, 0);
            ctx.quadraticCurveTo(0, lf.size * 0.62, -lf.size, 0);
            ctx.fill();
            ctx.restore();
        }
        ctx.drawImage(this.fg, 0, 0, w, h);
    };
    ForestScene.prototype._drawFog = function (ctx, w, h, t, from, to, opacity) {
        for (var i = from; i < to && i < this.fogBanks.length; i++) {
            var f = this.fogBanks[i];
            var span = w + f.w * 2;
            var x = (((f.x + t * f.sp + f.w) % span) + span) % span - f.w;
            var y = f.y + Math.sin(t * 0.16 + f.ph) * h * 0.008;
            ctx.save();
            ctx.globalCompositeOperation = 'screen';
            ctx.globalAlpha = f.a * opacity * (0.86 + 0.14 * Math.sin(t * 0.21 + f.ph));
            ctx.drawImage(this.fogSprite, x - f.w * 0.5, y - f.h * 0.5, f.w, f.h);
            ctx.restore();
        }
    };

    /* ================================ 4. OCEAN ================================ */
    function OceanScene() {}
    OceanScene.prototype.init = function (w, h, dpr) {
        this.w = w; this.h = h;
        var horizon = h * 0.535;
        this.horizon = horizon;
        var sunX = w * (this._newArt ? 1200 / 1920 : 0.615), sunY = this._newArt ? h * 485 / 1080 : horizon - h * 0.058, sunR = h * 0.052;
        this.sunX = sunX; this.sunY = sunY; this.sunR = sunR;

        this.sky = artworkLayer(this, 'base', w, h, dpr, function (ctx) {
            var g = ctx.createLinearGradient(0, 0, 0, horizon);
            g.addColorStop(0, '#202B45');
            g.addColorStop(0.32, '#414C68');
            g.addColorStop(0.58, '#796A83');
            g.addColorStop(0.78, '#AE8589');
            g.addColorStop(0.92, '#CB9C89');
            g.addColorStop(1, '#E0BC9B');
            ctx.fillStyle = g; ctx.fillRect(0, 0, w, horizon);
            skyDetail(ctx, w, h, horizon, 1004, [220, 181, 173], [238, 186, 148], 'day');

            // звёзды в верхней части неба
            var sr = mulberry32(0x0CEA);
            for (var i = 0; i < 70; i++) {
                var x = sr() * w, y = sr() * horizon * 0.45;
                var a = (0.2 + sr() * 0.55) * (1 - y / (horizon * 0.48));
                ctx.fillStyle = 'rgba(230,235,255,' + Math.max(0, a).toFixed(2) + ')';
                ctx.beginPath(); ctx.arc(x, y, 0.4 + sr() * 1.0, 0, TAU); ctx.fill();
            }
            // солнечное сияние
            var glow = ctx.createRadialGradient(sunX, sunY, 0, sunX, sunY, h * 0.46);
            glow.addColorStop(0, 'rgba(255,222,165,0.62)');
            glow.addColorStop(0.18, 'rgba(255,176,125,0.36)');
            glow.addColorStop(0.45, 'rgba(230,125,110,0.14)');
            glow.addColorStop(1, 'rgba(180,100,130,0)');
            ctx.fillStyle = glow; ctx.fillRect(0, 0, w, horizon);

            var disc = ctx.createRadialGradient(sunX - sunR * 0.2, sunY - sunR * 0.2, 0, sunX, sunY, sunR);
            disc.addColorStop(0, '#FFF7DE');
            disc.addColorStop(0.55, '#FFE0AE');
            disc.addColorStop(1, '#FFB982');
            ctx.fillStyle = disc;
            ctx.beginPath(); ctx.arc(sunX, sunY, sunR, 0, TAU); ctx.fill();

            // дальний мыс слева
            ctx.fillStyle = '#2A2949';
            ctx.beginPath();
            ctx.moveTo(0, horizon);
            ctx.lineTo(0, horizon - h * 0.035);
            ctx.quadraticCurveTo(w * 0.07, horizon - h * 0.048, w * 0.15, horizon - h * 0.018);
            ctx.quadraticCurveTo(w * 0.22, horizon - h * 0.004, w * 0.27, horizon);
            ctx.closePath(); ctx.fill();
            ctx.fillStyle = 'rgba(90,80,130,0.35)';
            ctx.beginPath();
            ctx.moveTo(0, horizon);
            ctx.lineTo(0, horizon - h * 0.012);
            ctx.quadraticCurveTo(w * 0.06, horizon - h * 0.018, w * 0.12, horizon);
            ctx.closePath(); ctx.fill();

            // море
            var sea = ctx.createLinearGradient(0, horizon, 0, h);
            sea.addColorStop(0, '#8B5B72');
            sea.addColorStop(0.16, '#543F63');
            sea.addColorStop(0.42, '#232B50');
            sea.addColorStop(0.75, '#0E1934');
            sea.addColorStop(1, '#070E1F');
            ctx.fillStyle = sea; ctx.fillRect(0, horizon, w, h - horizon);
            var hz = ctx.createLinearGradient(0, horizon, 0, horizon + h * 0.05);
            hz.addColorStop(0, 'rgba(255,200,150,0.30)');
            hz.addColorStop(1, 'rgba(255,200,150,0)');
            ctx.fillStyle = hz; ctx.fillRect(0, horizon, w, h * 0.05);
        });

        // перистые облака
        this.cloudWarm = makeSoftSprite(256, [[255, 195, 160, 0.26], [228, 148, 142, 0.20], [255, 225, 195, 0.18]], 0xC10D, 3.2);
        this.cloudCool = makeSoftSprite(256, [[160, 128, 172, 0.24], [105, 95, 145, 0.18], [220, 160, 170, 0.15]], 0xC20E, 3.0);
        var cr = mulberry32(0x5150);
        this.clouds = [];
        for (var i = 0; i < 9; i++) {
            this.clouds.push({
                x: rr(cr, -0.15, 1.15) * w,
                y: rr(cr, 0.08, 0.47) * h,
                w: rr(cr, 0.26, 0.54) * w,
                h: rr(cr, 0.075, 0.14) * h,
                sp: rr(cr, 2.2, 6.0),
                a: rr(cr, 0.45, 0.95)
            });
        }
        for (var c = 0; c < this.clouds.length; c++) this.clouds[c].sprite = (c % 2 ? this.cloudCool : this.cloudWarm);

        // волны
        this.waves = [];
        var waveR = mulberry32(0x0CEA2);
        for (var b = 0; b < 8; b++) {
            var tt = b / 7;
            var col = [Math.round(lerp(92, 8, tt)), Math.round(lerp(70, 18, tt)), Math.round(lerp(105, 44, tt))];
            this.waves.push({
                y: horizon + Math.pow(b / 8, 1.32) * (h - horizon),
                amp: lerp(1.4, 13, tt) * (h / 900),
                len: lerp(w * 0.10, w * 0.34, tt),
                sp: lerp(0.26, 0.62, tt),
                ph: waveR() * TAU,
                col: col,
                alpha: lerp(0.55, 1, tt),
                hi: tt
            });
        }
        // блики солнца на воде
        this.glints = [];
        var gr = mulberry32(0x601D);
        for (var q = 0; q < 74; q++) {
            var gy = horizon + Math.pow(gr(), 1.35) * (h - horizon);
            var depth = (gy - horizon) / (h - horizon);
            var spread = (14 + depth * w * 0.14);
            this.glints.push({
                x: sunX + rr(gr, -1, 1) * spread,
                y: gy,
                len: rr(gr, 4, 20) * (0.5 + depth * 1.8) * (w / 1600 + 0.45),
                th: lerp(0.8, 2.2, depth),
                sp: 0.8 + gr() * 1.8,
                ph: gr() * TAU,
                a: rr(gr, 0.22, 0.62),
                c: gr() < 0.4 ? [255, 238, 200] : [255, 196, 138]
            });
        }
        // пена на переднем плане
        this.foam = [];
        var fr = mulberry32(0xF0A3);
        for (var f = 0; f < 40; f++) {
            this.foam.push({ x: fr() * w, y: h * (0.88 + fr() * 0.10), len: rr(fr, 8, 38), a: rr(fr, 0.12, 0.35), ph: fr() * TAU, sp: 0.5 + fr() * 1.2 });
        }
        // чайки
        this.birds = [
            { x: w * 0.18, y: h * 0.20, sp: 11, sc: 1.0, ph: 0.4 },
            { x: w * 0.22, y: h * 0.24, sp: 9, sc: 0.78, ph: 2.1 },
            { x: w * 0.70, y: h * 0.16, sp: 8, sc: 0.86, ph: 3.7 }
        ];
        this.tstar = [];
        var sr = mulberry32(0x881);
        for (var s = 0; s < 16; s++) this.tstar.push({ x: sr() * w, y: sr() * horizon * 0.34, r: 0.8 + sr(), sp: 0.6 + sr() * 1.4, ph: sr() * TAU });
        // маленький парусник на горизонте
        this.boat = { x: w * 0.27, y: horizon - h * 0.006, sp: 5.2, sc: h / 900 + 0.35 };
        // брызги-искры на гребнях
        this.spray = [];
        var spr2 = mulberry32(0x5EA);
        for (var sp3 = 0; sp3 < 34; sp3++) {
            this.spray.push({
                x: spr2() * w, y: horizon + Math.pow(spr2(), 1.15) * (h - horizon) * 0.9,
                r: 0.7 + spr2() * 1.5, sp: 0.7 + spr2() * 1.6, ph: spr2() * TAU,
                drift: 4 + spr2() * 12
            });
        }
        this._frame = function (ctx, w2, h2, t) { this.draw(ctx, w2, h2, t); }.bind(this);
    };
    OceanScene.prototype.draw = function (ctx, w, h, t) {
        var horizon = this.horizon, sunX = this.sunX, sunY = this.sunY;
        ctx.drawImage(this.sky, 0, 0, w, h);

        // звёзды
        for (var s = 0; s < this.tstar.length; s++) {
            var st = this.tstar[s];
            var a = 0.25 + 0.55 * (0.5 + 0.5 * Math.sin(t * st.sp + st.ph));
            ctx.fillStyle = 'rgba(230,235,255,' + a.toFixed(3) + ')';
            ctx.beginPath(); ctx.arc(st.x, st.y, st.r, 0, TAU); ctx.fill();
        }

        // пульсирующий ореол солнца
        ctx.save();
        ctx.globalCompositeOperation = 'screen';
        var pulse = 1 + 0.05 * Math.sin(t * 0.4);
        var halo = ctx.createRadialGradient(sunX, sunY, 0, sunX, sunY, h * 0.30 * pulse);
        halo.addColorStop(0, 'rgba(255,214,160,0.22)');
        halo.addColorStop(0.35, 'rgba(255,160,120,0.10)');
        halo.addColorStop(1, 'rgba(255,140,110,0)');
        ctx.fillStyle = halo;
        ctx.fillRect(sunX - h * 0.34, sunY - h * 0.34, h * 0.68, h * 0.68);
        ctx.restore();

        // облака
        for (var c = 0; c < this.clouds.length; c++) {
            var cl = this.clouds[c];
            var span = w + cl.w * 1.6;
            var cx = (((cl.x + t * cl.sp + cl.w * 0.8) % span) + span) % span - cl.w * 0.8;
            ctx.save();
            ctx.globalAlpha = cl.a * (0.88 + 0.12 * Math.sin(t * 0.1 + c));
            ctx.drawImage(cl.sprite, cx - cl.w * 0.5, cl.y - cl.h * 0.5, cl.w, cl.h);
            ctx.restore();
        }

        // чайки
        ctx.save();
        ctx.strokeStyle = 'rgba(30,25,45,0.55)';
        ctx.lineCap = 'round';
        for (var b = 0; b < this.birds.length; b++) {
            var bd = this.birds[b];
            var bx = (((bd.x + t * bd.sp) % (w + 200)) + (w + 200)) % (w + 200) - 100;
            var by = bd.y + Math.sin(t * 0.5 + bd.ph) * 10;
            var flap = Math.sin(t * 4.2 + bd.ph) * 0.5 + 0.5;
            var wing = 8 * bd.sc * (0.65 + 0.35 * flap);
            ctx.lineWidth = 1.6 * bd.sc;
            ctx.beginPath();
            ctx.moveTo(bx - wing, by - wing * 0.32 * (0.5 + flap));
            ctx.quadraticCurveTo(bx - wing * 0.35, by - wing * 0.55, bx, by);
            ctx.quadraticCurveTo(bx + wing * 0.35, by - wing * 0.55, bx + wing, by - wing * 0.32 * (0.5 + flap));
            ctx.stroke();
        }
        ctx.restore();

        ctx.save(); if (this._newArt) oceanClip(ctx, w, h);
        // парусник медленно идёт вдоль горизонта
        (function (self) {
            var span = w + 260;
            var bx = (((self.boat.x + t * self.boat.sp + 130) % span) + span) % span - 130;
            var bob = Math.sin(t * 0.85) * 1.6 * self.boat.sc;
            var by = self.boat.y + bob;
            var sc = self.boat.sc;
            ctx.save();
            ctx.fillStyle = 'rgba(34,26,48,0.62)';
            ctx.beginPath();
            ctx.moveTo(bx - 20 * sc, by);
            ctx.quadraticCurveTo(bx, by + 7 * sc, bx + 22 * sc, by);
            ctx.lineTo(bx + 16 * sc, by + 4 * sc);
            ctx.lineTo(bx - 15 * sc, by + 4 * sc);
            ctx.closePath(); ctx.fill();
            ctx.beginPath();
            ctx.moveTo(bx - 1 * sc, by - 1 * sc);
            ctx.lineTo(bx - 1 * sc, by - 36 * sc);
            ctx.quadraticCurveTo(bx + 17 * sc, by - 20 * sc, bx + 14 * sc, by - 4 * sc);
            ctx.closePath(); ctx.fill();
            ctx.globalAlpha = 0.72;
            ctx.beginPath();
            ctx.moveTo(bx - 4 * sc, by - 2 * sc);
            ctx.lineTo(bx - 4 * sc, by - 30 * sc);
            ctx.quadraticCurveTo(bx - 17 * sc, by - 16 * sc, bx - 15 * sc, by - 3 * sc);
            ctx.closePath(); ctx.fill();
            ctx.restore();
        })(this);

        // волны
        for (var i = 0; i < this.waves.length; i++) {
            var wv = this.waves[i];
            var yTop = wv.y;
            var nextY = (i + 1 < this.waves.length) ? this.waves[i + 1].y : h;
            var g = ctx.createLinearGradient(0, yTop, 0, Math.min(h, nextY + h * 0.14));
            g.addColorStop(0, rgba(wv.col[0] + 22, wv.col[1] + 18, wv.col[2] + 18, wv.alpha));
            g.addColorStop(0.55, rgba(wv.col[0], wv.col[1], wv.col[2], wv.alpha));
            g.addColorStop(1, rgba(Math.max(0, wv.col[0] - 12), Math.max(0, wv.col[1] - 10), Math.max(0, wv.col[2] - 12), wv.alpha));
            ctx.fillStyle = g;
            ctx.beginPath();
            var step = Math.max(12, w / 110);
            var first = true;
            for (var x = -step; x <= w + step; x += step) {
                var yy = yTop + Math.sin(x / wv.len * TAU + t * wv.sp + wv.ph) * wv.amp
                    + Math.sin(x / wv.len * TAU * 2.23 - t * wv.sp * 0.72 + wv.ph * 1.7) * wv.amp * 0.36;
                if (first) { ctx.moveTo(x, yy); first = false; } else ctx.lineTo(x, yy);
            }
            ctx.lineTo(w + step, h + 4);
            ctx.lineTo(-step, h + 4);
            ctx.closePath();
            ctx.fill();

            // светлый гребень волны
            ctx.strokeStyle = 'rgba(' + (wv.hi > 0.5 ? '255,220,195' : '255,235,210') + ',' + lerp(0.16, 0.07, wv.hi).toFixed(3) + ')';
            ctx.lineWidth = lerp(1.0, 2.2, wv.hi);
            ctx.beginPath();
            first = true;
            for (var x2 = -step; x2 <= w + step; x2 += step) {
                var yy2 = yTop + Math.sin(x2 / wv.len * TAU + t * wv.sp + wv.ph) * wv.amp
                    + Math.sin(x2 / wv.len * TAU * 2.23 - t * wv.sp * 0.72 + wv.ph * 1.7) * wv.amp * 0.36;
                if (first) { ctx.moveTo(x2, yy2); first = false; } else ctx.lineTo(x2, yy2);
            }
            ctx.stroke();
        }

        // солнечная дорожка
        ctx.save();
        ctx.globalCompositeOperation = 'screen';
        ctx.save();
        ctx.beginPath();
        ctx.rect(0, horizon, w, h - horizon);
        ctx.clip();
        ctx.save();
        ctx.translate(sunX, horizon);
        ctx.scale(0.58, 1);
        var colGlow = ctx.createRadialGradient(0, 0, 0, 0, 0, h * 0.44);
        colGlow.addColorStop(0, 'rgba(255,210,150,0.22)');
        colGlow.addColorStop(0.34, 'rgba(255,180,125,0.12)');
        colGlow.addColorStop(0.70, 'rgba(255,160,115,0.04)');
        colGlow.addColorStop(1, 'rgba(255,150,110,0)');
        ctx.fillStyle = colGlow;
        ctx.beginPath(); ctx.arc(0, 0, h * 0.44, 0, TAU); ctx.fill();
        ctx.restore();
        ctx.restore();
        for (var q = 0; q < this.glints.length; q++) {
            var gl = this.glints[q];
            var ga = gl.a * (0.34 + 0.66 * Math.pow(0.5 + 0.5 * Math.sin(t * gl.sp + gl.ph), 1.6));
            ctx.fillStyle = rgba(gl.c[0], gl.c[1], gl.c[2], ga.toFixed(3));
            var wob = Math.sin(t * 0.7 + gl.ph) * 4;
            ctx.fillRect(gl.x + wob - gl.len / 2, gl.y, gl.len, gl.th);
        }
        // брызги на воде
        for (var sp4 = 0; sp4 < this.spray.length; sp4++) {
            var sk = this.spray[sp4];
            var sx2 = (((sk.x + t * sk.drift) % (w + 20)) + (w + 20)) % (w + 20) - 10;
            var sy2 = sk.y + Math.sin(t * sk.sp + sk.ph) * 5;
            var sa2 = Math.pow(0.5 + 0.5 * Math.sin(t * sk.sp * 1.5 + sk.ph), 3) * 0.65;
            if (sa2 < 0.04) continue;
            ctx.fillStyle = 'rgba(255,238,218,' + sa2.toFixed(3) + ')';
            ctx.beginPath(); ctx.arc(sx2, sy2, sk.r, 0, TAU); ctx.fill();
        }
        // пена
        for (var f = 0; f < this.foam.length; f++) {
            var fm = this.foam[f];
            var fa = fm.a * (0.45 + 0.55 * Math.sin(t * fm.sp + fm.ph));
            if (fa <= 0) continue;
            ctx.fillStyle = 'rgba(235,225,225,' + fa.toFixed(3) + ')';
            ctx.beginPath();
            ctx.ellipse(fm.x + Math.sin(t * 0.3 + fm.ph) * 18, fm.y, fm.len, 1.3, 0, 0, TAU);
            ctx.fill();
        }
        ctx.restore();
        ctx.restore();
    };

    /* ================================ 5. SAKURA ================================= */
    function SakuraScene() {}
    SakuraScene.prototype.init = function (w, h, dpr) {
        this.w = w; this.h = h;
        var r = mulberry32(0x5A4B);
        var self = this;

        this.base = artworkLayer(this, 'base', w, h, dpr, function (ctx) {
            var sky = ctx.createLinearGradient(0, 0, 0, h);
            sky.addColorStop(0, '#322D48');
            sky.addColorStop(0.28, '#5B536E');
            sky.addColorStop(0.55, '#A68A9D');
            sky.addColorStop(0.76, '#D4A8A3');
            sky.addColorStop(0.9, '#EBC6AD');
            sky.addColorStop(1, '#D5ABA5');
            ctx.fillStyle = sky; ctx.fillRect(0, 0, w, h);
            skyDetail(ctx, w, h, h*0.76, 1005, [218, 182, 193], [237, 200, 182], 'day');
            // мягкое закатное свечение
            var glow = ctx.createRadialGradient(w * 0.30, h * 0.62, 0, w * 0.30, h * 0.62, w * 0.55);
            glow.addColorStop(0, 'rgba(255,225,195,0.34)');
            glow.addColorStop(0.45, 'rgba(255,190,170,0.14)');
            glow.addColorStop(1, 'rgba(255,170,160,0)');
            ctx.fillStyle = glow; ctx.fillRect(0, 0, w, h);
            // звёзды в верхней части
            var sr = mulberry32(0x7411);
            for (var i = 0; i < 60; i++) {
                var x = sr() * w, y = sr() * h * 0.28;
                var a = (0.22 + sr() * 0.5) * (1 - y / (h * 0.32));
                ctx.fillStyle = 'rgba(255,245,245,' + Math.max(0, a).toFixed(2) + ')';
                ctx.beginPath(); ctx.arc(x, y, 0.4 + sr() * 1.0, 0, TAU); ctx.fill();
            }
            // далёкие холмы
            ctx.fillStyle = '#6A5A82';
            ctx.beginPath();
            ctx.moveTo(0, h * 0.78);
            ctx.quadraticCurveTo(w * 0.16, h * 0.66, w * 0.36, h * 0.75);
            ctx.quadraticCurveTo(w * 0.55, h * 0.82, w * 0.74, h * 0.71);
            ctx.quadraticCurveTo(w * 0.89, h * 0.665, w, h * 0.745);
            ctx.lineTo(w, h); ctx.lineTo(0, h); ctx.closePath(); ctx.fill();
            // туман в долине
            var mist = ctx.createLinearGradient(0, h * 0.70, 0, h * 0.84);
            mist.addColorStop(0, 'rgba(250,220,215,0)');
            mist.addColorStop(0.55, 'rgba(250,220,215,0.26)');
            mist.addColorStop(1, 'rgba(250,220,215,0)');
            ctx.fillStyle = mist; ctx.fillRect(0, h * 0.68, w, h * 0.2);
            // второй план холмов
            ctx.fillStyle = '#514668';
            ctx.beginPath();
            ctx.moveTo(0, h * 0.86);
            ctx.quadraticCurveTo(w * 0.22, h * 0.77, w * 0.47, h * 0.84);
            ctx.quadraticCurveTo(w * 0.72, h * 0.90, w, h * 0.79);
            ctx.lineTo(w, h); ctx.lineTo(0, h); ctx.closePath(); ctx.fill();
            // вода/луг внизу с отражением неба
            var low = ctx.createLinearGradient(0, h * 0.85, 0, h);
            low.addColorStop(0, 'rgba(215,150,155,0.25)');
            low.addColorStop(0.35, '#705C7C');
            low.addColorStop(1, '#2E2C4A');
            ctx.fillStyle = low; ctx.fillRect(0, h * 0.84, w, h * 0.16);
            // мягкое тёплое пятно отражения на воде (без прямоугольных краёв)
            ctx.save();
            ctx.translate(w * 0.43, h * 0.925);
            ctx.scale(1, 0.22);
            var sh = ctx.createRadialGradient(0, 0, 0, 0, 0, w * 0.30);
            sh.addColorStop(0, 'rgba(255,215,190,0.20)');
            sh.addColorStop(0.5, 'rgba(255,210,185,0.10)');
            sh.addColorStop(1, 'rgba(255,215,190,0)');
            ctx.fillStyle = sh;
            ctx.beginPath(); ctx.arc(0, 0, w * 0.30, 0, TAU); ctx.fill();
            ctx.restore();
        });

        // спрайты цветков
        function makeBlossom(size, palette, seed) {
            return makeLayer(size, size, 1, function (ctx, W, H) {
                var rr2 = mulberry32(seed);
                var cx = W / 2, cy = H / 2;
                var petals = 5;
                for (var i = 0; i < petals; i++) {
                    var ang = (i / petals) * TAU - Math.PI / 2 + (rr2() - 0.5) * 0.25;
                    var len = W * (0.34 + rr2() * 0.06);
                    var wd = len * 0.46;
                    ctx.save();
                    ctx.translate(cx, cy);
                    ctx.rotate(ang);
                    ctx.translate(len * 0.50, 0);
                    var g = ctx.createRadialGradient(0, 0, 0, 0, 0, len * 0.6);
                    g.addColorStop(0, palette[1]);
                    g.addColorStop(0.62, palette[0]);
                    g.addColorStop(1, palette[2]);
                    ctx.fillStyle = g;
                    ctx.beginPath();
                    ctx.moveTo(-len * 0.5, 0);
                    ctx.quadraticCurveTo(-len * 0.12, -wd, len * 0.38, -wd * 0.55);
                    ctx.quadraticCurveTo(len * 0.62, 0, len * 0.38, wd * 0.55);
                    ctx.quadraticCurveTo(-len * 0.12, wd, -len * 0.5, 0);
                    ctx.fill();
                    ctx.restore();
                }
                ctx.fillStyle = 'rgba(255,214,150,0.9)';
                ctx.beginPath(); ctx.arc(cx, cy, W * 0.065, 0, TAU); ctx.fill();
                ctx.fillStyle = 'rgba(255,150,175,0.7)';
                for (var k = 0; k < 5; k++) {
                    var a2 = k / 5 * TAU;
                    ctx.beginPath(); ctx.arc(cx + Math.cos(a2) * W * 0.085, cy + Math.sin(a2) * W * 0.085, W * 0.025, 0, TAU); ctx.fill();
                }
            });
        }
        var b1 = makeBlossom(64, ['#FFD5E0', '#FF9FBC', '#FFF0F4'], 11);
        var b2 = makeBlossom(64, ['#FFE2E9', '#FFB6CB', '#FFFAFC'], 12);
        var b3 = makeBlossom(64, ['#F9C2D4', '#F58FB1', '#FFE8EF'], 13);
        var bSprites = [b1, b2, b3];

        // ветви с цветами
        this.branch = artworkLayer(this, 'branch', w, h, dpr, function (ctx) {
            var br = mulberry32(0x8A71);
            ctx.lineCap = 'round';
            function blossomCarpet(x, y, radius, count, seed) {
                var z = mulberry32(seed);
                for (var i = 0; i < count; i++) {
                    var a = z() * TAU, d = Math.sqrt(z()) * radius;
                    var bx = x + Math.cos(a) * d, by = y + Math.sin(a) * d * 0.72;
                    var sz = Math.max(8, Math.min(28, rr(z, 0.12, 0.26) * radius));
                    var sp = bSprites[Math.floor(z() * bSprites.length) % bSprites.length];
                    ctx.save();
                    ctx.translate(bx, by);
                    ctx.rotate(z() * TAU);
                    ctx.globalAlpha = rr(z, 0.68, 0.96);
                    ctx.drawImage(sp, -sz / 2, -sz / 2, sz, sz);
                    ctx.restore();
                }
            }
            function branch(x, y, angle, len, width, depth, seed) {
                var z = mulberry32(seed);
                var bend = rr(z, -0.15, 0.15);
                var x2 = x + Math.cos(angle) * len;
                var y2 = y + Math.sin(angle) * len;
                var cx = x + Math.cos(angle + bend) * len * 0.55;
                var cy = y + Math.sin(angle + bend) * len * 0.55;
                ctx.strokeStyle = depth === 0 ? '#2A1C28' : '#362531';
                ctx.lineWidth = width;
                ctx.beginPath();
                ctx.moveTo(x, y);
                ctx.quadraticCurveTo(cx, cy, x2, y2);
                ctx.stroke();
                // цветы вдоль ветки
                if (depth > 0) {
                    var n = Math.max(3, Math.round(len / 28));
                    for (var i = 0; i < n; i++) {
                        var t = ((i + 0.5) / n) * 0.82 + 0.12;
                        var mt = 1 - t;
                        var px = mt * mt * x + 2 * mt * t * cx + t * t * x2 + rr(z, -1, 1) * len * 0.10;
                        var py = mt * mt * y + 2 * mt * t * cy + t * t * y2 + rr(z, -1, 1) * len * 0.10;
                        var cnt = depth >= 2 ? 4 : 2;
                        for (var k = 0; k < cnt; k++) {
                            var sz = rr(z, 10, 22) * (h / 900 + 0.45);
                            var sp = bSprites[Math.floor(z() * bSprites.length) % bSprites.length];
                            ctx.save();
                            ctx.translate(px + rr(z, -14, 14), py + rr(z, -14, 14));
                            ctx.rotate(z() * TAU);
                            ctx.globalAlpha = rr(z, 0.74, 0.97);
                            ctx.drawImage(sp, -sz / 2, -sz / 2, sz, sz);
                            ctx.restore();
                        }
                    }
                    if (depth <= 1) blossomCarpet(x2, y2, Math.min(90, len * 0.48), 7, seed * 7 + 3);
                }
                if (depth > 0) {
                    var kids = 2 + (z() < 0.35 ? 1 : 0);
                    for (var c = 0; c < kids; c++) {
                        branch(x2, y2, angle + rr(z, -0.75, 0.75) * (c === 0 ? -1 : 1) * 0.9 + rr(z, -0.18, 0.18),
                            len * rr(z, 0.56, 0.72), width * 0.62, depth - 1, seed * 13 + c * 17 + 5);
                    }
                }
            }
            // верхняя левая ветвь
            branch(-w * 0.03, h * 0.05, 0.26, w * 0.16, Math.max(7, h * 0.013), 3, 101);
            // верхняя правая ветвь (зеркальная композиция)
            branch(w * 1.03, h * 0.04, Math.PI - 0.32, w * 0.15, Math.max(6, h * 0.012), 3, 202);
            // нижняя левая небольшая ветвь
            branch(-w * 0.02, h * 0.92, -0.42, w * 0.13, Math.max(6, h * 0.011), 2, 303);
            // цветочное облако в нижнем правом углу
            blossomCarpet(w * 0.93, h * 0.93, w * 0.12, 18, 909);
            blossomCarpet(w * 0.06, h * 0.09, w * 0.045, 10, 515);
        });

        // мягкие облака
        this.cloud = makeSoftSprite(256, [[255, 220, 225, 0.28], [225, 175, 200, 0.18], [255, 240, 238, 0.20]], 0x77A, 3.1);
        var cr = mulberry32(0x5A5A);
        this.clouds = [];
        for (var i = 0; i < 6; i++) {
            this.clouds.push({
                x: rr(cr, -0.1, 1.1) * w,
                y: rr(cr, 0.14, 0.52) * h,
                w: rr(cr, 0.30, 0.56) * w,
                h: rr(cr, 0.07, 0.13) * h,
                sp: rr(cr, 2.0, 5.5),
                a: rr(cr, 0.35, 0.72),
                ph: rr(cr, 0, TAU)
            });
        }

        // спрайты лепестков (3 оттенка)
        function makePetal(col1, col2) {
            return makeLayer(40, 40, 2, function (ctx, W, H) {
                ctx.translate(W / 2, H / 2);
                ctx.rotate(-0.5);
                var g = ctx.createLinearGradient(-W * 0.3, -H * 0.2, W * 0.3, H * 0.2);
                g.addColorStop(0, col1);
                g.addColorStop(1, col2);
                ctx.fillStyle = g;
                ctx.beginPath();
                ctx.moveTo(-W * 0.34, 0);
                ctx.bezierCurveTo(-W * 0.28, -H * 0.22, W * 0.10, -H * 0.26, W * 0.36, -H * 0.04);
                ctx.quadraticCurveTo(W * 0.44, 0, W * 0.36, H * 0.04);
                ctx.bezierCurveTo(W * 0.10, H * 0.26, -W * 0.28, H * 0.22, -W * 0.34, 0);
                ctx.fill();
                ctx.strokeStyle = 'rgba(255,255,255,0.28)';
                ctx.lineWidth = 1.2;
                ctx.beginPath(); ctx.moveTo(-W * 0.24, 0); ctx.quadraticCurveTo(0, -H * 0.02, W * 0.28, 0); ctx.stroke();
            });
        }
        this.petals = [makePetal('#FFD8E3', '#F497B9'), makePetal('#FFE8EE', '#F8B5CB'), makePetal('#FBC3D5', '#EE8AAD')];

        var pr = mulberry32(0x9E71);
        this.petalList = [];
        for (var p = 0; p < 64; p++) {
            var near = p > 42;
            this.petalList.push({
                x: pr() * w, y: pr() * h,
                vx: rr(pr, 10, 26) * (near ? 1.25 : 1),
                vy: rr(pr, 16, 40) * (near ? 1.25 : 1),
                amp: rr(pr, 12, 38),
                sw: rr(pr, 0.35, 0.9),
                ph: pr() * TAU,
                rot: pr() * TAU,
                vr: rr(pr, -0.5, 0.5),
                size: (near ? rr(pr, 15, 28) : rr(pr, 8, 16)) * (h / 900 + 0.4),
                alpha: near ? rr(pr, 0.72, 0.95) : rr(pr, 0.42, 0.78),
                near: near,
                sprite: Math.floor(pr() * 3) % 3
            });
        }
        // мягкое боке
        this.bokeh = makeOrbSprite(64, [255, 220, 226]);
        var bkr = mulberry32(0xB0CE);
        this.bokehList = [];
        for (var b = 0; b < 12; b++) {
            this.bokehList.push({
                x: bkr() * w, y: rr(bkr, 0.2, 0.95) * h, r: rr(bkr, 18, 60), sp: rr(bkr, 0.06, 0.16), ph: bkr() * TAU, a: rr(bkr, 0.04, 0.11)
            });
        }
        this._frame = function (ctx, w2, h2, t) { this.draw(ctx, w2, h2, t); }.bind(this);
    };
    SakuraScene.prototype.draw = function (ctx, w, h, t) {
        ctx.drawImage(this.base, 0, 0, w, h);

        // облака
        for (var c = 0; c < this.clouds.length; c++) {
            var cl = this.clouds[c];
            var span = w + cl.w * 1.6;
            var cx = (((cl.x + t * cl.sp + cl.w * 0.8) % span) + span) % span - cl.w * 0.8;
            ctx.save();
            ctx.globalAlpha = cl.a * (0.9 + 0.1 * Math.sin(t * 0.13 + cl.ph));
            ctx.drawImage(this.cloud, cx - cl.w * 0.5, cl.y - cl.h * 0.5, cl.w, cl.h);
            ctx.restore();
        }

        // боке
        ctx.save();
        ctx.globalCompositeOperation = 'screen';
        for (var b = 0; b < this.bokehList.length; b++) {
            var bk = this.bokehList[b];
            var bx = bk.x + Math.sin(t * bk.sp + bk.ph) * 30;
            var by = bk.y + Math.cos(t * bk.sp * 0.8 + bk.ph) * 18;
            ctx.globalAlpha = bk.a * (0.72 + 0.28 * Math.sin(t * 0.4 + bk.ph));
            ctx.drawImage(this.bokeh, bx - bk.r, by - bk.r, bk.r * 2, bk.r * 2);
        }
        ctx.restore();

        // дальние лепестки (за ветвями)
        this._drawPetals(ctx, w, h, t, false);
        // ветви с лёгким покачиванием
        ctx.save();
        ctx.translate(Math.sin(t * 0.28) * 2.2, Math.sin(t * 0.21 + 1.3) * 1.2);
        ctx.drawImage(this.branch, 0, 0, w, h);
        ctx.restore();
        // ближние лепестки
        this._drawPetals(ctx, w, h, t, true);
    };
    SakuraScene.prototype._drawPetals = function (ctx, w, h, t, near) {
        for (var i = 0; i < this.petalList.length; i++) {
            var p = this.petalList[i];
            if (p.near !== near) continue;
            var spanX = w + 140, spanY = h + 120;
            var x = (((p.x + t * p.vx + Math.sin(t * p.sw + p.ph) * p.amp) % spanX) + spanX) % spanX - 70;
            var y = (((p.y + t * p.vy) % spanY) + spanY) % spanY - 60;
            var rot = p.rot + t * p.vr + Math.sin(t * p.sw * 0.8 + p.ph) * 0.9;
            ctx.save();
            ctx.globalAlpha = p.alpha;
            ctx.translate(x, y);
            ctx.rotate(rot);
            // лёгкое «дыхание» лепестка
            var sq = 0.82 + 0.18 * Math.sin(t * p.sw * 1.3 + p.ph * 1.7);
            ctx.scale(1, sq);
            ctx.drawImage(this.petals[p.sprite], -p.size / 2, -p.size / 2, p.size, p.size);
            ctx.restore();
        }
    };

    /* ================================ 6. DESERT ================================= */
    function DesertScene() {}
    DesertScene.prototype.init = function (w, h, dpr) {
        this.w = w; this.h = h;
        var horizon = h * 0.615;
        this.horizon = horizon;
        var sunX = w * 0.70, sunY = h * 0.475, sunR = h * 0.052;
        this.sunX = sunX; this.sunY = sunY; this.sunR = sunR;
        var self = this;

        this.base = artworkLayer(this, 'base', w, h, dpr, function (ctx) {
            var sky = ctx.createLinearGradient(0, 0, 0, horizon);
            sky.addColorStop(0, '#392F46');
            sky.addColorStop(0.30, '#67546A');
            sky.addColorStop(0.58, '#A58182');
            sky.addColorStop(0.80, '#CF9D82');
            sky.addColorStop(1, '#E4B792');
            ctx.fillStyle = sky; ctx.fillRect(0, 0, w, horizon + 2);
            skyDetail(ctx, w, h, horizon, 1006, [223, 187, 172], [234, 190, 144], 'day');
            // сияние солнца
            var glow = ctx.createRadialGradient(sunX, sunY, 0, sunX, sunY, h * 0.42);
            glow.addColorStop(0, 'rgba(255,224,170,0.58)');
            glow.addColorStop(0.22, 'rgba(255,170,110,0.26)');
            glow.addColorStop(0.55, 'rgba(220,120,95,0.09)');
            glow.addColorStop(1, 'rgba(150,90,100,0)');
            ctx.fillStyle = glow; ctx.fillRect(0, 0, w, horizon);
            var disc = ctx.createRadialGradient(sunX - sunR * 0.2, sunY - sunR * 0.2, 0, sunX, sunY, sunR);
            disc.addColorStop(0, '#FFF8E2');
            disc.addColorStop(0.5, '#FFE1B0');
            disc.addColorStop(1, '#FFC088');
            ctx.fillStyle = disc;
            ctx.beginPath(); ctx.arc(sunX, sunY, sunR, 0, TAU); ctx.fill();

            // дюны: дальняя → ближняя
            function dune(baseY, amp, seed, topC, botC, highlight) {
                var r = mulberry32(seed);
                var p0 = rr(r, 0.20, 0.34) * w, p1 = rr(r, 0.64, 0.82) * w;
                var y0 = baseY - amp * rr(r, 0.35, 0.65);
                var y1 = baseY - amp * rr(r, 0.85, 1.15);
                var y2 = baseY - amp * rr(r, 0.25, 0.55);
                var g = ctx.createLinearGradient(0, baseY - amp, 0, h);
                g.addColorStop(0, topC);
                g.addColorStop(1, botC);
                ctx.fillStyle = g;
                ctx.beginPath();
                ctx.moveTo(-2, h);
                ctx.lineTo(-2, baseY - amp * 0.35);
                ctx.quadraticCurveTo(p0, y0, p1, y1);
                ctx.quadraticCurveTo(w * 0.93, y2, w + 2, baseY - amp * 0.5);
                ctx.lineTo(w + 2, h);
                ctx.closePath(); ctx.fill();
                // подсветка гребня
                ctx.strokeStyle = highlight;
                ctx.lineWidth = Math.max(1.2, h * 0.0015);
                ctx.beginPath();
                ctx.moveTo(-2, baseY - amp * 0.35);
                ctx.quadraticCurveTo(p0, y0, p1, y1);
                ctx.quadraticCurveTo(w * 0.93, y2, w + 2, baseY - amp * 0.5);
                ctx.stroke();
            }
            dune(h * 0.66, h * 0.12, 0xD001, '#C98D6D', '#B37457', 'rgba(255,215,175,0.28)');
            dune(h * 0.74, h * 0.13, 0xD002, '#BC7B5B', '#9B5F43', 'rgba(255,208,165,0.28)');
            dune(h * 0.83, h * 0.13, 0xD003, '#A96A4B', '#7E4B35', 'rgba(255,205,160,0.22)');
            dune(h * 0.95, h * 0.15, 0xD004, '#865237', '#4F2E22', 'rgba(255,198,150,0.18)');
            // тонкие линии ряби на песке
            var rr2 = mulberry32(0xD009);
            ctx.strokeStyle = 'rgba(255,210,165,0.10)';
            ctx.lineWidth = 1.1;
            for (var i = 0; i < 16; i++) {
                var yy = h * rr2(0.76, 0.99);
                var xx = w * rr2(0.05, 0.85);
                var ll = w * rr2(0.06, 0.20);
                ctx.beginPath();
                ctx.moveTo(xx, yy);
                ctx.quadraticCurveTo(xx + ll * 0.5, yy - 6, xx + ll, yy + 2);
                ctx.stroke();
            }
        });

        this.cloud = makeSoftSprite(256, [[255, 200, 160, 0.24], [220, 150, 140, 0.16], [255, 230, 195, 0.14]], 0xC105, 3.3);
        var cr = mulberry32(0xD100);
        this.clouds = [];
        for (var i = 0; i < 7; i++) {
            this.clouds.push({
                x: rr(cr, -0.15, 1.15) * w,
                y: rr(cr, 0.10, 0.46) * h,
                w: rr(cr, 0.24, 0.50) * w,
                h: rr(cr, 0.055, 0.11) * h,
                sp: rr(cr, 1.8, 5.0),
                a: rr(cr, 0.35, 0.78),
                ph: rr(cr, 0, TAU)
            });
        }

        // пыльный ветер (спрайт)
        this.dust = makeSoftSprite(256, [[255, 220, 175, 0.22], [225, 178, 130, 0.16], [255, 240, 210, 0.12]], 0xD1A5, 3.8);
        var dr = mulberry32(0xD2A0);
        this.dustBanks = [];
        for (var d = 0; d < 8; d++) {
            this.dustBanks.push({
                x: rr(dr, -0.1, 1.1) * w,
                y: rr(dr, 0.65, 0.96) * h,
                w: rr(dr, 0.25, 0.55) * w,
                h: rr(dr, 0.04, 0.10) * h,
                sp: rr(dr, 14, 34) * (w / 1600 + 0.35),
                a: rr(dr, 0.10, 0.26),
                ph: dr() * TAU
            });
        }
        // песчинки
        var sr = mulberry32(0xD300);
        this.sand = [];
        for (var s = 0; s < 130; s++) {
            var depth = sr();
            this.sand.push({
                x: sr() * w, y: rr(sr, 0.56, 1.02) * h,
                vx: rr(sr, 16, 46) * (0.6 + depth * 0.7) * (w / 1600 + 0.3),
                r: (0.6 + sr() * 1.7) * (0.7 + depth * 0.7),
                amp: rr(sr, 1.5, 7),
                sp: rr(sr, 0.5, 1.4), ph: sr() * TAU,
                a: rr(sr, 0.12, 0.5) * (0.6 + depth * 0.5)
            });
        }

        // сухие травинки на переднем плане
        function makeGrass(seed) {
            return makeLayer(160, 160, 2, function (ctx, W, H) {
                var r = mulberry32(seed);
                ctx.lineCap = 'round';
                for (var i = 0; i < 11; i++) {
                    var bx = W * (0.36 + r() * 0.28);
                    var tipX = bx + rr(r, -0.36, 0.36) * W;
                    var tipY = H * rr(r, 0.06, 0.44);
                    ctx.strokeStyle = i % 3 === 0 ? 'rgba(54,33,24,0.92)' : 'rgba(38,23,18,0.95)';
                    ctx.lineWidth = rr(r, 1.2, 2.6);
                    ctx.beginPath();
                    ctx.moveTo(bx, H);
                    ctx.quadraticCurveTo(bx + (tipX - bx) * 0.28, (H + tipY) * 0.55, tipX, tipY);
                    ctx.stroke();
                }
            });
        }
        this.grassSprites = [makeGrass(41), makeGrass(42), makeGrass(43)];
        this.tufts = [
            { x: w * 0.05, y: h * 1.005, s: h * 0.19, sp: 0.9, ph: 0.3 },
            { x: w * 0.12, y: h * 1.01, s: h * 0.15, sp: 1.1, ph: 1.4 },
            { x: w * 0.93, y: h * 1.005, s: h * 0.20, sp: 0.85, ph: 2.2 },
            { x: w * 0.86, y: h * 1.015, s: h * 0.14, sp: 1.05, ph: 4.1 },
            { x: w * 0.77, y: h * 1.02, s: h * 0.11, sp: 1.2, ph: 5.0 }
        ];
        // птицы
        this.birds = [
            { x: w * 0.25, y: h * 0.22, sp: 9, sc: 0.85, ph: 0.3 },
            { x: w * 0.31, y: h * 0.26, sp: 8, sc: 0.65, ph: 2.0 }
        ];
        // караван на дальней дюне
        this.caravan = { x: w * 0.08, y: horizon + h * 0.022, sp: 6.2, sc: h / 900 + 0.30 };
        this._frame = function (ctx, w2, h2, t) { this.draw(ctx, w2, h2, t); }.bind(this);
    };
    DesertScene.prototype.draw = function (ctx, w, h, t) {
        ctx.drawImage(this.base, 0, 0, w, h);

        // пульсация тепла
        ctx.save();
        ctx.globalCompositeOperation = 'screen';
        var pulse = 1 + 0.03 * Math.sin(t * 0.33);
        var halo = ctx.createRadialGradient(this.sunX, this.sunY, 0, this.sunX, this.sunY, h * 0.28 * pulse);
        halo.addColorStop(0, 'rgba(255,214,160,0.18)');
        halo.addColorStop(0.45, 'rgba(255,160,110,0.07)');
        halo.addColorStop(1, 'rgba(255,140,100,0)');
        ctx.fillStyle = halo;
        ctx.fillRect(this.sunX - h * 0.3, this.sunY - h * 0.3, h * 0.6, h * 0.6);
        ctx.restore();

        // облака
        for (var c = 0; c < this.clouds.length; c++) {
            var cl = this.clouds[c];
            var span = w + cl.w * 1.6;
            var cx = (((cl.x + t * cl.sp + cl.w * 0.8) % span) + span) % span - cl.w * 0.8;
            ctx.save();
            ctx.globalAlpha = cl.a * (0.9 + 0.1 * Math.sin(t * 0.12 + cl.ph));
            ctx.drawImage(this.cloud, cx - cl.w * 0.5, cl.y - cl.h * 0.5, cl.w, cl.h);
            ctx.restore();
        }

        // караван идёт по дюне
        (function (self) {
            var span = w + 340;
            var baseX = (((self.caravan.x + t * self.caravan.sp + 170) % span) + span) % span - 170;
            var sc = self.caravan.sc;
            var by = self.caravan.y;
            ctx.save();
            ctx.fillStyle = 'rgba(58,34,32,0.58)';
            for (var ci = 0; ci < 3; ci++) {
                var cx = baseX - ci * 27 * sc;
                var walk = Math.sin(t * 2.4 + ci * 1.3) * 0.8 * sc;
                var cy = by + ci * 1.2 * sc;
                var s2 = sc * (ci === 2 ? 0.82 : 1);
                ctx.beginPath();
                ctx.ellipse(cx, cy - 9 * s2 + walk * 0.3, 8.5 * s2, 4.4 * s2, 0, 0, TAU);
                ctx.fill();
                ctx.beginPath();
                ctx.arc(cx - 2 * s2, cy - 14 * s2, 4.6 * s2, Math.PI, 0); ctx.fill();
                ctx.lineWidth = Math.max(1, 1.8 * s2);
                ctx.strokeStyle = 'rgba(58,34,32,0.58)';
                ctx.beginPath();
                ctx.moveTo(cx + 6 * s2, cy - 11 * s2);
                ctx.quadraticCurveTo(cx + 10 * s2, cy - 19 * s2, cx + 12 * s2, cy - 17 * s2);
                ctx.lineTo(cx + 15 * s2, cy - 17 * s2);
                ctx.stroke();
                // ноги
                ctx.lineWidth = Math.max(1.1, 1.9 * s2);
                for (var lgi = 0; lgi < 4; lgi++) {
                    var lx = cx + (-5 + lgi * 3.4) * s2;
                    var swing = Math.sin(t * 2.4 + ci * 1.3 + lgi * 1.7) * 2.2 * s2;
                    ctx.beginPath(); ctx.moveTo(lx, cy - 5 * s2); ctx.lineTo(lx + swing, cy + 1 * s2); ctx.stroke();
                }
            }
            ctx.restore();
        })(this);

        // птицы
        ctx.save();
        ctx.strokeStyle = 'rgba(45,30,38,0.55)';
        ctx.lineCap = 'round';
        for (var b = 0; b < this.birds.length; b++) {
            var bd = this.birds[b];
            var bx = (((bd.x + t * bd.sp) % (w + 180)) + (w + 180)) % (w + 180) - 90;
            var by = bd.y + Math.sin(t * 0.5 + bd.ph) * 8;
            var flap = 0.5 + 0.5 * Math.sin(t * 4.4 + bd.ph);
            var wing = 7.5 * bd.sc * (0.65 + 0.35 * flap);
            ctx.lineWidth = 1.5 * bd.sc;
            ctx.beginPath();
            ctx.moveTo(bx - wing, by - wing * 0.32 * (0.5 + flap));
            ctx.quadraticCurveTo(bx - wing * 0.35, by - wing * 0.55, bx, by);
            ctx.quadraticCurveTo(bx + wing * 0.35, by - wing * 0.55, bx + wing, by - wing * 0.32 * (0.5 + flap));
            ctx.stroke();
        }
        ctx.restore();

        // пыльные шлейфы вдоль дюн
        ctx.save();
        ctx.globalCompositeOperation = 'screen';
        for (var d = 0; d < this.dustBanks.length; d++) {
            var db = this.dustBanks[d];
            var span2 = w + db.w * 2;
            var dx = (((db.x + t * db.sp + db.w) % span2) + span2) % span2 - db.w;
            ctx.globalAlpha = db.a * (0.75 + 0.25 * Math.sin(t * 0.35 + db.ph));
            ctx.drawImage(this.dust, dx - db.w * 0.5, db.y - db.h * 0.5 + Math.sin(t * 0.22 + db.ph) * 5, db.w, db.h);
        }
        // песчинки
        for (var s = 0; s < this.sand.length; s++) {
            var sp = this.sand[s];
            var x = (((sp.x + t * sp.vx) % (w + 40)) + (w + 40)) % (w + 40) - 20;
            var y = sp.y + Math.sin(t * sp.sp + sp.ph) * sp.amp;
            var a = sp.a * (0.55 + 0.45 * Math.sin(t * sp.sp * 1.7 + sp.ph * 2));
            ctx.fillStyle = 'rgba(255,228,188,' + Math.max(0, a).toFixed(3) + ')';
            ctx.beginPath(); ctx.arc(x, y, sp.r, 0, TAU); ctx.fill();
        }
        ctx.restore();

        // колышущаяся сухая трава
        for (var g = 0; g < this.tufts.length; g++) {
            var tf = this.tufts[g];
            var sprite = this.grassSprites[g % this.grassSprites.length];
            var sway = Math.sin(t * tf.sp + tf.ph) * 0.075 + Math.sin(t * tf.sp * 2.1 + tf.ph) * 0.025;
            ctx.save();
            ctx.translate(tf.x, tf.y);
            ctx.rotate(sway);
            ctx.drawImage(sprite, -tf.s * 0.5, -tf.s, tf.s, tf.s);
            ctx.restore();
        }
    };

    /* ================================ 7. MEADOW ================================= */
    function MeadowScene() {}
    MeadowScene.prototype.init = function (w, h, dpr) {
        this.w = w; this.h = h;
        var horizon = h * 0.54;
        this.horizon = horizon;
        var self = this;

        this.base = artworkLayer(this, 'base', w, h, dpr, function (ctx) {
            var sky = ctx.createLinearGradient(0, 0, 0, horizon);
            sky.addColorStop(0, '#3E687D');
            sky.addColorStop(0.38, '#7D9DA9');
            sky.addColorStop(0.72, '#BAC8BE');
            sky.addColorStop(0.92, '#D5D6B6');
            sky.addColorStop(1, '#E3D8AE');
            ctx.fillStyle = sky; ctx.fillRect(0, 0, w, horizon + h * 0.15);
            skyDetail(ctx, w, h, horizon, 1007, [206, 221, 210], [230, 223, 174], 'day');
            // мягкое солнце справа сверху
            var sx = w * 0.78, sy = h * 0.16;
            var glow = ctx.createRadialGradient(sx, sy, 0, sx, sy, w * 0.42);
            glow.addColorStop(0, 'rgba(255,244,205,0.55)');
            glow.addColorStop(0.25, 'rgba(255,232,175,0.25)');
            glow.addColorStop(0.65, 'rgba(255,220,160,0.07)');
            glow.addColorStop(1, 'rgba(255,220,160,0)');
            ctx.fillStyle = glow; ctx.fillRect(0, 0, w, horizon);
            // дальние холмы
            ctx.fillStyle = '#7C9A93';
            ctx.beginPath();
            ctx.moveTo(0, horizon + 10);
            ctx.quadraticCurveTo(w * 0.18, horizon - h * 0.075, w * 0.40, horizon + h * 0.005);
            ctx.quadraticCurveTo(w * 0.62, horizon + h * 0.06, w * 0.82, horizon - h * 0.04);
            ctx.quadraticCurveTo(w * 0.93, horizon - h * 0.06, w, horizon - h * 0.01);
            ctx.lineTo(w, h); ctx.lineTo(0, h); ctx.closePath(); ctx.fill();
            // полоса тумана
            var mist = ctx.createLinearGradient(0, horizon - h * 0.03, 0, horizon + h * 0.08);
            mist.addColorStop(0, 'rgba(245,238,220,0)');
            mist.addColorStop(0.5, 'rgba(245,238,220,0.26)');
            mist.addColorStop(1, 'rgba(245,238,220,0)');
            ctx.fillStyle = mist; ctx.fillRect(0, horizon - h * 0.03, w, h * 0.12);
            // средние холмы
            ctx.fillStyle = '#5E8572';
            ctx.beginPath();
            ctx.moveTo(0, horizon + h * 0.10);
            ctx.quadraticCurveTo(w * 0.22, horizon - h * 0.015, w * 0.46, horizon + h * 0.075);
            ctx.quadraticCurveTo(w * 0.72, horizon + h * 0.16, w, horizon + h * 0.055);
            ctx.lineTo(w, h); ctx.lineTo(0, h); ctx.closePath(); ctx.fill();
            // маленькие ели на средних холмах (силуэты у линии горизонта)
            var tr = mulberry32(0x7EE1);
            for (var i = 0; i < 36; i++) {
                var tx = (i + rr(tr, 0.1, 0.9)) / 36 * w;
                var u = tx / w;
                var baseY = horizon + h * 0.125 - Math.sin(u * Math.PI * 1.15) * h * 0.045;
                var th = rr(tr, 0.012, 0.024) * h;
                ctx.fillStyle = 'rgba(47,79,64,' + rr(tr, 0.45, 0.72).toFixed(2) + ')';
                var tw = th * rr(tr, 0.30, 0.42);
                ctx.beginPath();
                ctx.moveTo(tx, baseY - th);
                ctx.lineTo(tx + tw, baseY - th * 0.22);
                ctx.lineTo(tx + tw * 0.28, baseY - th * 0.34);
                ctx.lineTo(tx + tw * 0.8, baseY);
                ctx.lineTo(tx - tw * 0.8, baseY);
                ctx.lineTo(tx - tw * 0.28, baseY - th * 0.34);
                ctx.lineTo(tx - tw, baseY - th * 0.22);
                ctx.closePath();
                ctx.fill();
            }
            // луг
            var ground = ctx.createLinearGradient(0, horizon + h * 0.12, 0, h);
            ground.addColorStop(0, '#5D8662');
            ground.addColorStop(0.35, '#41684C');
            ground.addColorStop(0.72, '#294734');
            ground.addColorStop(1, '#15281F');
            ctx.fillStyle = ground;
            ctx.beginPath();
            ctx.moveTo(0, horizon + h * 0.14);
            ctx.quadraticCurveTo(w * 0.28, horizon + h * 0.09, w * 0.54, horizon + h * 0.14);
            ctx.quadraticCurveTo(w * 0.78, horizon + h * 0.18, w, horizon + h * 0.11);
            ctx.lineTo(w, h); ctx.lineTo(0, h); ctx.closePath(); ctx.fill();
            // солнечная дорожка по траве
            var lr = ctx.createRadialGradient(w * 0.70, horizon + h * 0.24, 0, w * 0.70, horizon + h * 0.24, w * 0.42);
            lr.addColorStop(0, 'rgba(240,232,170,0.24)');
            lr.addColorStop(0.5, 'rgba(220,225,160,0.08)');
            lr.addColorStop(1, 'rgba(200,220,150,0)');
            ctx.fillStyle = lr; ctx.fillRect(0, horizon + h * 0.05, w, h);
        });

        this.cloudSprites = [
            makeSoftSprite(256, [[255, 252, 245, 0.34], [230, 238, 248, 0.24], [255, 255, 255, 0.26]], 0x7C1, 2.9),
            makeSoftSprite(256, [[255, 248, 236, 0.28], [220, 232, 246, 0.20], [255, 255, 250, 0.22]], 0x7C2, 3.0)
        ];
        var cr = mulberry32(0x7C10);
        this.clouds = [];
        for (var i = 0; i < 8; i++) {
            this.clouds.push({
                x: rr(cr, -0.15, 1.15) * w,
                y: rr(cr, 0.06, 0.40) * h,
                w: rr(cr, 0.24, 0.48) * w,
                h: rr(cr, 0.07, 0.13) * h,
                sp: rr(cr, 3.0, 8.0),
                a: rr(cr, 0.42, 0.86),
                ph: rr(cr, 0, TAU),
                sprite: i % 2
            });
        }

        // трава: массив травинок с глубиной
        this.blades = [];
        var br = mulberry32(0x6A55);
        var nBlades = Math.floor(clamp(w / 7.5, 160, 420));
        for (var b = 0; b < nBlades; b++) {
            var depth = Math.pow(br(), 1.4); // больше дальних
            var x = br() * w;
            var baseY = h * (0.60 + depth * 0.46) + rr(br, -0.012, 0.012) * h;
            var height = h * lerp(0.035, 0.155, depth) * rr(br, 0.7, 1.25);
            var col;
            if (depth < 0.35) col = 'rgba(' + Math.round(lerp(110, 88, depth / 0.35)) + ',' + Math.round(lerp(150, 128, depth / 0.35)) + ',' + Math.round(lerp(106, 92, depth / 0.35)) + ',' + rr(br, 0.65, 0.9).toFixed(2) + ')';
            else if (depth < 0.7) col = 'rgba(' + Math.round(lerp(70, 46, (depth - 0.35) / 0.35)) + ',' + Math.round(lerp(112, 82, (depth - 0.35) / 0.35)) + ',' + Math.round(lerp(74, 56, (depth - 0.35) / 0.35)) + ',1)';
            else col = 'rgba(' + Math.round(lerp(34, 20, (depth - 0.7) / 0.3)) + ',' + Math.round(lerp(62, 38, (depth - 0.7) / 0.3)) + ',' + Math.round(lerp(44, 28, (depth - 0.7) / 0.3)) + ',1)';
            this.blades.push({
                x: x, baseY: baseY, height: height,
                width: Math.max(1.1, lerp(1.3, 3.4, depth) * (h / 900 + 0.4)),
                lean: rr(br, -0.10, 0.10),
                ph: br() * TAU,
                col: col,
                depth: depth,
                front: depth > 0.55
            });
        }
        this.blades.sort(function (a, b) { return a.depth - b.depth; });

        // цветы
        function makeFlower(col, center, petals) {
            return makeLayer(64, 64, 2, function (ctx, W, H) {
                var cx = W / 2, cy = H / 2;
                for (var i = 0; i < petals; i++) {
                    var a = i / petals * TAU;
                    ctx.save();
                    ctx.translate(cx, cy);
                    ctx.rotate(a);
                    ctx.fillStyle = col;
                    ctx.beginPath();
                    ctx.ellipse(0, -W * 0.20, W * 0.095, W * 0.17, 0, 0, TAU);
                    ctx.fill();
                    ctx.restore();
                }
                ctx.fillStyle = center;
                ctx.beginPath(); ctx.arc(cx, cy, W * 0.07, 0, TAU); ctx.fill();
            });
        }
        this.flowerSprites = [
            makeFlower('rgba(250,246,232,0.95)', '#E8B94E', 6),
            makeFlower('rgba(255,226,232,0.95)', '#F0C25D', 5),
            makeFlower('rgba(255,238,174,0.95)', '#C98A3C', 6),
            makeFlower('rgba(206,196,240,0.92)', '#F2D37A', 5)
        ];
        var fr = mulberry32(0xF10A);
        this.flowers = [];
        for (var f = 0; f < 46; f++) {
            var depthF = Math.pow(fr(), 1.25);
            var xF = fr() * w;
            var baseYF = h * (0.64 + depthF * 0.40);
            this.flowers.push({
                x: xF,
                baseY: baseYF,
                height: h * lerp(0.07, 0.17, depthF) * rr(fr, 0.8, 1.2),
                size: h * lerp(0.012, 0.028, depthF) * rr(fr, 0.8, 1.25) * (w / 1600 + 0.45),
                ph: fr() * TAU,
                sp: fr() * 0.4 + 0.5,
                depth: depthF,
                sprite: Math.floor(fr() * 4) % 4
            });
        }

        // пыльца
        this.pollen = makeOrbSprite(64, [255, 246, 200]);
        var pr = mulberry32(0x9011);
        this.pollenList = [];
        for (var p = 0; p < 46; p++) {
            this.pollenList.push({
                x: pr() * w, y: rr(pr, 0.38, 0.95) * h,
                r: rr(pr, 3.2, 8) * (w / 1600 + 0.45),
                vx: rr(pr, 5, 16), vy: rr(pr, -7, -1),
                amp: rr(pr, 8, 26), sw: rr(pr, 0.25, 0.65), ph: pr() * TAU,
                a: rr(pr, 0.16, 0.48)
            });
        }
        // бабочки
        this.butterflies = [
            { x: w * 0.28, y: h * 0.58, ax: w * 0.12, ay: h * 0.07, sp: 0.19, ph: 0.4, size: 5.2, col: 'rgba(250,238,196,0.92)' },
            { x: w * 0.66, y: h * 0.50, ax: w * 0.09, ay: h * 0.05, sp: 0.23, ph: 2.4, size: 4.2, col: 'rgba(232,206,240,0.86)' },
            { x: w * 0.48, y: h * 0.68, ax: w * 0.15, ay: h * 0.04, sp: 0.16, ph: 4.6, size: 3.6, col: 'rgba(255,225,190,0.9)' }
        ];
        // семена одуванчика, летящие по ветру
        this.seeds = [];
        var dsr = mulberry32(0x5EED);
        for (var si = 0; si < 16; si++) {
            this.seeds.push({
                x: dsr() * w, y: rr(dsr, 0.32, 0.86) * h,
                size: 4 + dsr() * 4,
                vx: 12 + dsr() * 22, vy: 4 + dsr() * 9,
                amp: 14 + dsr() * 26, sw: 0.5 + dsr() * 1.1, ph: dsr() * TAU,
                a: 0.4 + dsr() * 0.38
            });
        }
        // птицы в небе
        this.birds = [
            { x: w * 0.16, y: h * 0.17, sp: 15, sc: 0.9, ph: 0.2 },
            { x: w * 0.21, y: h * 0.21, sp: 14, sc: 0.66, ph: 1.7 },
            { x: w * 0.72, y: h * 0.13, sp: 12, sc: 0.74, ph: 3.1 }
        ];
        this._frame = function (ctx, w2, h2, t) { this.draw(ctx, w2, h2, t); }.bind(this);
    };
    MeadowScene.prototype.draw = function (ctx, w, h, t) {
        ctx.drawImage(this.base, 0, 0, w, h);

        // облака
        for (var c = 0; c < this.clouds.length; c++) {
            var cl = this.clouds[c];
            var span = w + cl.w * 1.6;
            var cx = (((cl.x + t * cl.sp + cl.w * 0.8) % span) + span) % span - cl.w * 0.8;
            ctx.save();
            ctx.globalAlpha = cl.a * (0.9 + 0.1 * Math.sin(t * 0.12 + cl.ph));
            ctx.drawImage(this.cloudSprites[cl.sprite], cx - cl.w * 0.5, cl.y - cl.h * 0.5, cl.w, cl.h);
            ctx.restore();
        }

        // птицы
        ctx.save();
        ctx.strokeStyle = 'rgba(48,48,66,0.5)';
        ctx.lineCap = 'round';
        for (var bd2 = 0; bd2 < this.birds.length; bd2++) {
            var bd = this.birds[bd2];
            var bx = (((bd.x + t * bd.sp) % (w + 200)) + (w + 200)) % (w + 200) - 100;
            var by = bd.y + Math.sin(t * 0.45 + bd.ph) * 11;
            var flap = 0.5 + 0.5 * Math.sin(t * 4.6 + bd.ph);
            var wing = 7.5 * bd.sc * (0.62 + 0.38 * flap);
            ctx.lineWidth = 1.5 * bd.sc;
            ctx.beginPath();
            ctx.moveTo(bx - wing, by - wing * 0.3 * (0.5 + flap));
            ctx.quadraticCurveTo(bx - wing * 0.35, by - wing * 0.55, bx, by);
            ctx.quadraticCurveTo(bx + wing * 0.35, by - wing * 0.55, bx + wing, by - wing * 0.3 * (0.5 + flap));
            ctx.stroke();
        }
        ctx.restore();

        ctx.save();
        if (this._newArt) {
            ctx.beginPath(); ctx.rect(0,0,w,h);
            var sx=w/1920, sy=h/1080;
            ctx.moveTo(1090*sx,675*sy);
            ctx.quadraticCurveTo(1300*sx,730*sy,1110*sx,806*sy);
            ctx.quadraticCurveTo(950*sx,879*sy,1100*sx,939*sy);
            ctx.quadraticCurveTo(1260*sx,994*sy,870*sx,1080*sy);
            ctx.lineTo(1420*sx,1080*sy);
            ctx.quadraticCurveTo(1520*sx,970*sy,1240*sx,928*sy);
            ctx.quadraticCurveTo(1080*sx,865*sy,1250*sx,802*sy);
            ctx.quadraticCurveTo(1430*sx,728*sy,1112*sx,675*sy);
            ctx.closePath(); ctx.clip('evenodd');
        }
        // трава: волна ветра идёт слева направо
        var windBase = Math.sin(t * 1.05);
        for (var b = 0; b < this.blades.length; b++) {
            var bl = this.blades[b];
            var wave = Math.sin(t * 1.15 + bl.x * 0.006 + bl.ph * 0.35) * 0.65
                + Math.sin(t * 1.95 + bl.x * 0.013 + bl.ph) * 0.25
                + windBase * 0.18;
            var bend = (bl.lean + wave * 0.22) * bl.height;
            var tx = bl.x + bend;
            var ty = bl.baseY - bl.height * (0.96 + 0.04 * Math.abs(wave));
            var bx = bl.x;
            var bw = bl.width;
            ctx.fillStyle = bl.col;
            ctx.beginPath();
            ctx.moveTo(bx - bw * 0.5, bl.baseY);
            ctx.quadraticCurveTo(bx + bend * 0.20 - bw * 0.35, bl.baseY - bl.height * 0.58, tx, ty);
            ctx.quadraticCurveTo(bx + bend * 0.55 + bw * 0.45, bl.baseY - bl.height * 0.45, bx + bw * 0.5, bl.baseY);
            ctx.closePath();
            ctx.fill();
        }

        // цветы на стеблях
        for (var f = 0; f < this.flowers.length; f++) {
            var fl = this.flowers[f];
            var wave2 = Math.sin(t * 1.15 + fl.x * 0.006 + fl.ph * 0.35) * 0.65
                + Math.sin(t * 1.95 + fl.x * 0.013 + fl.ph) * 0.25;
            var bend2 = wave2 * 0.22 * fl.height + (fl.x / w - 0.5) * 0.04 * fl.height;
            var fx = fl.x + bend2;
            var fy = fl.baseY - fl.height;
            // стебель
            ctx.strokeStyle = 'rgba(46,80,54,0.9)';
            ctx.lineWidth = Math.max(1.1, fl.size * 0.10);
            ctx.beginPath();
            ctx.moveTo(fl.x, fl.baseY);
            ctx.quadraticCurveTo(fl.x + bend2 * 0.35, fl.baseY - fl.height * 0.55, fx, fy);
            ctx.stroke();
            var spr = this.flowerSprites[fl.sprite];
            ctx.save();
            ctx.translate(fx, fy);
            ctx.rotate(bend2 * 0.018 + Math.sin(t * 1.3 + fl.ph) * 0.05);
            ctx.globalAlpha = lerp(0.75, 0.98, fl.depth);
            ctx.drawImage(spr, -fl.size / 2, -fl.size / 2, fl.size, fl.size);
            ctx.restore();
        }

        ctx.restore();
        // пыльца
        ctx.save();
        ctx.globalCompositeOperation = 'screen';
        for (var p = 0; p < this.pollenList.length; p++) {
            var po = this.pollenList[p];
            var spanX = w + 100, spanY = h + 100;
            var px = (((po.x + t * po.vx + Math.sin(t * po.sw + po.ph) * po.amp) % spanX) + spanX) % spanX - 50;
            var py = (((po.y + t * po.vy) % spanY) + spanY) % spanY - 50;
            var a = po.a * (0.55 + 0.45 * Math.sin(t * po.sw * 1.5 + po.ph * 1.7));
            if (a <= 0.01) continue;
            ctx.globalAlpha = a;
            ctx.drawImage(this.pollen, px - po.r, py - po.r, po.r * 2, po.r * 2);
        }
        ctx.restore();

        // семена одуванчика
        ctx.save();
        for (var si2 = 0; si2 < this.seeds.length; si2++) {
            var sd = this.seeds[si2];
            var sx = (((sd.x + t * sd.vx + Math.sin(t * sd.sw + sd.ph) * sd.amp) % (w + 80)) + (w + 80)) % (w + 80) - 40;
            var sy = (((sd.y + t * sd.vy + Math.cos(t * sd.sw * 0.7 + sd.ph) * 15) % (h + 60)) + (h + 60)) % (h + 60) - 30;
            ctx.save();
            ctx.translate(sx, sy);
            ctx.rotate(Math.sin(t * sd.sw + sd.ph) * 0.5);
            ctx.globalAlpha = sd.a;
            ctx.strokeStyle = 'rgba(255,252,238,0.9)';
            ctx.lineWidth = Math.max(0.7, sd.size * 0.12);
            ctx.beginPath();
            for (var rI = 0; rI < 6; rI++) {
                var ang = (rI / 6) * TAU;
                ctx.moveTo(0, 0);
                ctx.lineTo(Math.cos(ang) * sd.size, Math.sin(ang) * sd.size * 0.75 - sd.size * 0.35);
            }
            ctx.stroke();
            ctx.fillStyle = 'rgba(250,247,232,0.95)';
            ctx.beginPath(); ctx.arc(0, 0, sd.size * 0.22, 0, TAU); ctx.fill();
            ctx.restore();
        }
        ctx.restore();

        // бабочки
        for (var i = 0; i < this.butterflies.length; i++) {
            var bf = this.butterflies[i];
            var bx = bf.x + Math.sin(t * bf.sp + bf.ph) * bf.ax + Math.sin(t * bf.sp * 2.3 + bf.ph) * bf.ax * 0.18;
            var by = bf.y + Math.cos(t * bf.sp * 1.4 + bf.ph) * bf.ay + Math.sin(t * bf.sp * 3.1 + bf.ph) * bf.ay * 0.22;
            var flap = Math.abs(Math.sin(t * 7.5 + bf.ph));
            ctx.save();
            ctx.translate(bx, by);
            ctx.rotate(Math.cos(t * bf.sp + bf.ph) * 0.35);
            ctx.fillStyle = bf.col;
            var sz = bf.size * (w / 1600 + 0.55);
            ctx.beginPath();
            ctx.ellipse(-sz * 0.55 * (0.35 + 0.65 * flap), -sz * 0.15, sz * 0.62 * (0.45 + 0.55 * flap), sz * 0.72, -0.35, 0, TAU);
            ctx.fill();
            ctx.beginPath();
            ctx.ellipse(sz * 0.55 * (0.35 + 0.65 * flap), -sz * 0.15, sz * 0.62 * (0.45 + 0.55 * flap), sz * 0.72, 0.35, 0, TAU);
            ctx.fill();
            ctx.fillStyle = 'rgba(70,55,45,0.75)';
            ctx.beginPath(); ctx.ellipse(0, 0, sz * 0.10, sz * 0.42, 0, 0, TAU); ctx.fill();
            ctx.restore();
        }
    };

    /* ========================= НОВОГОДНИЕ ОБОИ ============================== */
    function NewYearScene() {}
    NewYearScene.prototype.init = function (w, h, dpr) {
        this.w = w; this.h = h;
        var horizon = h * 0.72;
        this.horizon = horizon;
        this.snow = [];
        var r = mulberry32(0x4E5959);
        var count = Math.min(190, Math.max(80, Math.floor(w * h / 9000)));
        for (var i = 0; i < count; i++) {
            this.snow.push({
                x: r() * w, y: r() * h, size: 0.8 + r() * 2.4,
                vx: -12 - r() * 22, vy: 22 + r() * 46, drift: 6 + r() * 18,
                ph: r() * TAU, a: 0.35 + r() * 0.55
            });
        }
        this.bulbs = [];
        var bulbCols = ['#ffd166', '#ff8ab8', '#8fe7ff', '#b9ff9e', '#ffe08a'];
        var br = mulberry32(0x9911);
        for (var b = 0; b < 26; b++) {
            var u = (b + 0.5) / 26;
            var tx = w * (0.20 + u * 0.16);
            var ty = h * (0.34 + u * 0.36) + (br() - 0.5) * 12;
            this.bulbs.push({ x: tx, y: ty, col: bulbCols[b % bulbCols.length], ph: br() * TAU, r: 3 + br() * 2.2 });
        }
        for (var g = 0; g < 22; g++) {
            var gu = (g + 0.5) / 22;
            this.bulbs.push({
                x: w * gu, y: h * 0.765 + Math.sin(gu * Math.PI) * h * 0.035 + (br() - 0.5) * 4,
                col: bulbCols[g % bulbCols.length], ph: br() * TAU, r: 2.4 + br() * 1.6
            });
        }
        this.base = makeLayer(w, h, dpr, function (ctx) {
            var sky = ctx.createLinearGradient(0, 0, 0, horizon + h * 0.08);
            sky.addColorStop(0, '#050818');
            sky.addColorStop(0.45, '#0c1638');
            sky.addColorStop(0.8, '#1e2352');
            sky.addColorStop(1, '#2a2b5e');
            ctx.fillStyle = sky; ctx.fillRect(0, 0, w, horizon + h * 0.08);
            var sr = mulberry32(0x1234);
            for (var i = 0; i < 180; i++) {
                var sx = sr() * w, sy = sr() * horizon * 0.82;
                var sa = 0.25 + sr() * 0.65;
                ctx.fillStyle = 'rgba(232,239,255,' + sa.toFixed(2) + ')';
                ctx.beginPath(); ctx.arc(sx, sy, 0.6 + sr() * 1.6, 0, TAU); ctx.fill();
            }
            // Луна
            var mx = w * 0.79, my = h * 0.17;
            var mg = ctx.createRadialGradient(mx, my, 0, mx, my, h * 0.22);
            mg.addColorStop(0, 'rgba(188,208,255,0.28)');
            mg.addColorStop(1, 'rgba(142,168,255,0)');
            ctx.fillStyle = mg; ctx.beginPath(); ctx.arc(mx, my, h * 0.22, 0, TAU); ctx.fill();
            ctx.fillStyle = '#eef2ff'; ctx.beginPath(); ctx.arc(mx, my, h * 0.045, 0, TAU); ctx.fill();
            // Дальние холмы
            var hill = ctx.createLinearGradient(0, h * 0.58, 0, h);
            hill.addColorStop(0, '#6376ad'); hill.addColorStop(1, '#202c55');
            ctx.fillStyle = hill;
            ctx.beginPath(); ctx.moveTo(0, h * 0.70);
            ctx.bezierCurveTo(w * 0.18, h * 0.58, w * 0.32, h * 0.70, w * 0.48, h * 0.68);
            ctx.bezierCurveTo(w * 0.66, h * 0.65, w * 0.80, h * 0.56, w, h * 0.66);
            ctx.lineTo(w, h); ctx.lineTo(0, h); ctx.closePath(); ctx.fill();
            // Снежный передний план
            var snowG = ctx.createLinearGradient(0, h * 0.68, 0, h);
            snowG.addColorStop(0, '#c9d7f5'); snowG.addColorStop(0.5, '#879bd1'); snowG.addColorStop(1, '#364574');
            ctx.fillStyle = snowG;
            ctx.beginPath(); ctx.moveTo(0, h * 0.78);
            ctx.bezierCurveTo(w * 0.24, h * 0.72, w * 0.44, h * 0.80, w * 0.64, h * 0.77);
            ctx.bezierCurveTo(w * 0.82, h * 0.74, w * 0.94, h * 0.76, w, h * 0.75);
            ctx.lineTo(w, h); ctx.lineTo(0, h); ctx.closePath(); ctx.fill();
            // Домики
            function house(x, y, s) {
                ctx.fillStyle = '#1c2545'; ctx.fillRect(x, y, 90 * s, 58 * s);
                ctx.fillStyle = '#d0ddf8';
                ctx.beginPath(); ctx.moveTo(x - 10 * s, y); ctx.lineTo(x + 45 * s, y - 38 * s);
                ctx.lineTo(x + 100 * s, y); ctx.closePath(); ctx.fill();
                ctx.fillStyle = '#ffd27a';
                ctx.fillRect(x + 18 * s, y + 18 * s, 20 * s, 20 * s);
                ctx.fillRect(x + 54 * s, y + 18 * s, 16 * s, 20 * s);
            }
            house(w * 0.56, h * 0.69, Math.max(0.6, w / 1800));
            house(w * 0.65, h * 0.72, Math.max(0.5, w / 2100));
            // Ёлка
            var tx = w * 0.285, baseY = h * 0.865, topY = h * 0.30, halfW = w * 0.105;
            var tg = ctx.createLinearGradient(0, topY, 0, baseY);
            tg.addColorStop(0, '#246b63'); tg.addColorStop(1, '#0a2832');
            ctx.fillStyle = '#3a2a22';
            ctx.fillRect(tx - w * 0.012, baseY - h * 0.02, w * 0.024, h * 0.09);
            var tiers = 4;
            for (var ti = 0; ti < tiers; ti++) {
                var y0 = lerp(topY, baseY - h * 0.03, ti / tiers);
                var y1 = lerp(topY, baseY - h * 0.03, (ti + 1.15) / tiers);
                var hw = halfW * (0.32 + ti * 0.23);
                var cx = tx + Math.sin(ti * 1.3) * w * 0.004;
                ctx.fillStyle = tg;
                ctx.beginPath(); ctx.moveTo(cx, y0);
                ctx.lineTo(cx - hw, y1); ctx.lineTo(cx + hw, y1); ctx.closePath(); ctx.fill();
                ctx.strokeStyle = 'rgba(215,232,252,0.22)'; ctx.lineWidth = 1.4;
                ctx.beginPath(); ctx.moveTo(cx, y0 + (y1 - y0) * 0.1);
                ctx.lineTo(cx - hw * 0.72, y1); ctx.stroke();
            }
            // Звезда
            ctx.fillStyle = '#ffe08a';
            ctx.beginPath();
            for (var k = 0; k < 10; k++) {
                var ang = -Math.PI / 2 + k * Math.PI / 5;
                var rad = (k % 2 === 0) ? h * 0.036 : h * 0.015;
                var px = tx + Math.cos(ang) * rad, py = topY + Math.sin(ang) * rad;
                if (k === 0) ctx.moveTo(px, py); else ctx.lineTo(px, py);
            }
            ctx.closePath(); ctx.fill();
            // Гильзы на снегу
            ctx.strokeStyle = 'rgba(46,59,104,0.9)'; ctx.lineWidth = 2.2;
            ctx.beginPath(); ctx.moveTo(0, h * 0.79);
            ctx.bezierCurveTo(w * 0.26, h * 0.86, w * 0.50, h * 0.84, w * 0.72, h * 0.79);
            ctx.bezierCurveTo(w * 0.84, h * 0.76, w * 0.94, h * 0.78, w, h * 0.80);
            ctx.stroke();
        });
        this.aurora = makeSoftSprite(Math.min(600, Math.max(320, w * 0.46)), [
            [90, 220, 190, 0.22], [120, 150, 255, 0.18], [255, 150, 210, 0.12]
        ], 0x5151, 2.6);
    };
    NewYearScene.prototype.draw = function (ctx, w, h, t) {
        ctx.drawImage(this.base, 0, 0, w, h);
        // мягкое северное сияние
        ctx.save();
        ctx.globalCompositeOperation = 'screen';
        var ax = w * 0.52 + Math.sin(t * 0.08) * w * 0.08;
        var ay = h * 0.22 + Math.cos(t * 0.11) * h * 0.03;
        ctx.globalAlpha = 0.55 + 0.15 * Math.sin(t * 0.4);
        ctx.drawImage(this.aurora, ax - w * 0.34, ay - h * 0.12, w * 0.68, h * 0.34);
        ctx.restore();
        // вспышки фейерверков
        function firework(cx, cy, col, phase, scale) {
            var cycle = 3.4;
            var life = ((t + phase) % cycle) / cycle;
            if (life > 0.62) return;
            var p = life / 0.62;
            var ease = 1 - Math.pow(1 - p, 2.2);
            var rad = h * 0.13 * scale * ease;
            ctx.save();
            ctx.strokeStyle = col; ctx.lineWidth = 1.8; ctx.lineCap = 'round';
            ctx.globalAlpha = Math.max(0, 1 - p) * 0.9;
            for (var i = 0; i < 16; i++) {
                var ang = i * TAU / 16 + phase;
                var r0 = rad * 0.42, r1 = rad * (0.85 + 0.12 * Math.sin(i * 2.1));
                ctx.beginPath();
                ctx.moveTo(cx + Math.cos(ang) * r0, cy + Math.sin(ang) * r0 * 0.9 + p * p * h * 0.02);
                ctx.lineTo(cx + Math.cos(ang) * r1, cy + Math.sin(ang) * r1 * 0.9 + p * p * h * 0.03);
                ctx.stroke();
            }
            var g = ctx.createRadialGradient(cx, cy, 0, cx, cy, rad * 0.7);
            g.addColorStop(0, col); g.addColorStop(1, 'rgba(0,0,0,0)');
            ctx.globalAlpha *= 0.22; ctx.fillStyle = g;
            ctx.beginPath(); ctx.arc(cx, cy, rad * 0.7, 0, TAU); ctx.fill();
            ctx.restore();
        }
        firework(w * 0.24, h * 0.24, '#ffd27a', 0.2, 0.9);
        firework(w * 0.43, h * 0.17, '#ff8ab8', 1.5, 0.75);
        firework(w * 0.63, h * 0.22, '#8fe7ff', 2.6, 0.85);
        // мерцающие огоньки на ёлке и гирлянде
        for (var b = 0; b < this.bulbs.length; b++) {
            var bl = this.bulbs[b];
            var pulse = 0.55 + 0.45 * Math.sin(t * 2.1 + bl.ph);
            ctx.save();
            ctx.globalCompositeOperation = 'screen';
            var g2 = ctx.createRadialGradient(bl.x, bl.y, 0, bl.x, bl.y, bl.r * 4.5);
            g2.addColorStop(0, bl.col);
            g2.addColorStop(1, 'rgba(0,0,0,0)');
            ctx.globalAlpha = 0.55 * pulse;
            ctx.fillStyle = g2;
            ctx.beginPath(); ctx.arc(bl.x, bl.y, bl.r * 4.5, 0, TAU); ctx.fill();
            ctx.restore();
            ctx.fillStyle = bl.col;
            ctx.globalAlpha = 0.65 + 0.35 * pulse;
            ctx.beginPath(); ctx.arc(bl.x, bl.y, bl.r, 0, TAU); ctx.fill();
            ctx.globalAlpha = 1;
        }
        // снегопад
        for (var i = 0; i < this.snow.length; i++) {
            var f = this.snow[i];
            var x = (((f.x + t * f.vx + Math.sin(t * 0.7 + f.ph) * f.drift) % (w + 30)) + (w + 30)) % (w + 30) - 15;
            var y = (((f.y + t * f.vy) % (h + 20)) + (h + 20)) % (h + 20) - 10;
            ctx.fillStyle = 'rgba(255,255,255,' + f.a.toFixed(2) + ')';
            ctx.beginPath(); ctx.arc(x, y, f.size, 0, TAU); ctx.fill();
        }
    };

    function WinterTaleScene() {}
    WinterTaleScene.prototype.init = function (w, h, dpr) {
        this.w = w; this.h = h;
        this.snow = [];
        var r = mulberry32(0xA1CE);
        var count = Math.min(210, Math.max(90, Math.floor(w * h / 8500)));
        for (var i = 0; i < count; i++) {
            this.snow.push({
                x: r() * w, y: r() * h, size: 0.7 + r() * 2.6,
                vx: -8 - r() * 18, vy: 16 + r() * 40, drift: 5 + r() * 16,
                ph: r() * TAU, a: 0.3 + r() * 0.55
            });
        }
        this.stars = [];
        for (var j = 0; j < 70; j++) {
            this.stars.push({ x: r() * w, y: r() * h * 0.55, r: 0.5 + r() * 1.4, ph: r() * TAU });
        }
        this.base = makeLayer(w, h, dpr, function (ctx) {
            var sky = ctx.createLinearGradient(0, 0, 0, h * 0.78);
            sky.addColorStop(0, '#071021'); sky.addColorStop(0.48, '#12304d');
            sky.addColorStop(0.8, '#28456e'); sky.addColorStop(1, '#0c1a30');
            ctx.fillStyle = sky; ctx.fillRect(0, 0, w, h * 0.82);
            // дальние горы
            var far = ctx.createLinearGradient(0, h * 0.55, 0, h);
            far.addColorStop(0, '#4c6294'); far.addColorStop(1, '#223253');
            ctx.fillStyle = far;
            ctx.beginPath(); ctx.moveTo(0, h * 0.72);
            ctx.bezierCurveTo(w * 0.25, h * 0.60, w * 0.48, h * 0.74, w * 0.72, h * 0.68);
            ctx.bezierCurveTo(w * 0.86, h * 0.63, w * 0.95, h * 0.70, w, h * 0.71);
            ctx.lineTo(w, h); ctx.lineTo(0, h); ctx.closePath(); ctx.fill();
            // снежная земля
            var sg = ctx.createLinearGradient(0, h * 0.72, 0, h);
            sg.addColorStop(0, '#d6e7fb'); sg.addColorStop(0.55, '#8fa9d3'); sg.addColorStop(1, '#394d7d');
            ctx.fillStyle = sg;
            ctx.beginPath(); ctx.moveTo(0, h * 0.80);
            ctx.bezierCurveTo(w * 0.22, h * 0.74, w * 0.45, h * 0.83, w * 0.68, h * 0.79);
            ctx.bezierCurveTo(w * 0.84, h * 0.76, w * 0.95, h * 0.80, w, h * 0.78);
            ctx.lineTo(w, h); ctx.lineTo(0, h); ctx.closePath(); ctx.fill();
            // ели
            function pine(x, baseY, height, halfW) {
                ctx.fillStyle = '#143d44';
                ctx.fillRect(x - height * 0.035, baseY - height * 0.10, height * 0.07, height * 0.12);
                var layers = 4;
                for (var i = 0; i < layers; i++) {
                    var top = baseY - height + i * height * 0.20;
                    var bot = baseY - height * 0.16 - (layers - 1 - i) * height * 0.07;
                    var hw = halfW * (0.38 + i * 0.22);
                    ctx.fillStyle = i < 2 ? '#205556' : '#1a4a4e';
                    ctx.beginPath(); ctx.moveTo(x, top - i * height * 0.03);
                    ctx.lineTo(x - hw, bot); ctx.lineTo(x + hw, bot); ctx.closePath(); ctx.fill();
                    ctx.fillStyle = 'rgba(214,231,251,0.55)';
                    ctx.beginPath(); ctx.moveTo(x, top - i * height * 0.03);
                    ctx.lineTo(x - hw * 0.55, bot - (bot - top) * 0.10);
                    ctx.lineTo(x + hw * 0.05, bot - (bot - top) * 0.02); ctx.closePath(); ctx.fill();
                }
            }
            pine(w * 0.12, h * 0.90, h * 0.62, w * 0.085);
            pine(w * 0.88, h * 0.92, h * 0.58, w * 0.08);
            pine(w * 0.37, h * 0.85, h * 0.34, w * 0.055);
            // избушка
            var hx = w * 0.56, hy = h * 0.70, hs = Math.max(0.72, w / 1900);
            ctx.fillStyle = '#2a2233';
            ctx.fillRect(hx, hy, 200 * hs, 120 * hs);
            ctx.fillStyle = '#e6efff';
            ctx.beginPath(); ctx.moveTo(hx - 24 * hs, hy); ctx.lineTo(hx + 100 * hs, hy - 96 * hs);
            ctx.lineTo(hx + 224 * hs, hy); ctx.closePath(); ctx.fill();
            ctx.fillStyle = '#b9c9eb';
            ctx.beginPath(); ctx.moveTo(hx - 24 * hs, hy); ctx.lineTo(hx + 100 * hs, hy - 96 * hs);
            ctx.lineTo(hx + 100 * hs, hy - 70 * hs); ctx.lineTo(hx + 4 * hs, hy); ctx.closePath(); ctx.fill();
            ctx.fillStyle = '#ffd88a';
            ctx.fillRect(hx + 32 * hs, hy + 34 * hs, 48 * hs, 44 * hs);
            ctx.strokeStyle = '#2a2233'; ctx.lineWidth = 4 * hs;
            ctx.beginPath(); ctx.moveTo(hx + 56 * hs, hy + 34 * hs); ctx.lineTo(hx + 56 * hs, hy + 78 * hs);
            ctx.moveTo(hx + 32 * hs, hy + 56 * hs); ctx.lineTo(hx + 80 * hs, hy + 56 * hs); ctx.stroke();
            ctx.fillStyle = '#3d2f45';
            ctx.fillRect(hx + 128 * hs, hy + 36 * hs, 42 * hs, 84 * hs);
            ctx.fillStyle = '#ffd88a';
            ctx.beginPath(); ctx.arc(hx + 160 * hs, hy + 82 * hs, 3.5 * hs, 0, TAU); ctx.fill();
            // гирлянда на карнизе
            ctx.strokeStyle = '#5a4a6c'; ctx.lineWidth = 2 * hs;
            ctx.beginPath(); ctx.moveTo(hx - 10 * hs, hy + 2 * hs);
            ctx.quadraticCurveTo(hx + 100 * hs, hy + 34 * hs, hx + 212 * hs, hy + 2 * hs); ctx.stroke();
            var gc = ['#ffd166', '#ff8ab8', '#8fe7ff', '#b9ff9e'];
            for (var g = 0; g < 9; g++) {
                var gu = (g + 0.5) / 9;
                var gx = hx - 10 * hs + gu * 222 * hs;
                var gy = hy + 2 * hs + Math.sin(gu * Math.PI) * 22 * hs;
                ctx.fillStyle = gc[g % gc.length];
                ctx.beginPath(); ctx.arc(gx, gy, 4.2 * hs, 0, TAU); ctx.fill();
            }
        });
        this.auroraSprite = makeSoftSprite(Math.min(620, Math.max(320, w * 0.5)), [
            [100, 235, 205, 0.24], [140, 170, 255, 0.2], [255, 150, 210, 0.14]
        ], 0x77AA, 2.8);
    };
    WinterTaleScene.prototype.draw = function (ctx, w, h, t) {
        ctx.drawImage(this.base, 0, 0, w, h);
        // северное сияние
        ctx.save();
        ctx.globalCompositeOperation = 'screen';
        var ax = w * 0.46 + Math.sin(t * 0.06) * w * 0.10;
        var ay = h * 0.17 + Math.cos(t * 0.09) * h * 0.03;
        ctx.globalAlpha = 0.6 + 0.2 * Math.sin(t * 0.36 + 1.2);
        ctx.drawImage(this.auroraSprite, ax - w * 0.38, ay - h * 0.13, w * 0.76, h * 0.38);
        var ax2 = w * 0.66 + Math.cos(t * 0.05 + 1.1) * w * 0.09;
        ctx.globalAlpha = 0.36 + 0.14 * Math.sin(t * 0.28 + 2.4);
        ctx.drawImage(this.auroraSprite, ax2 - w * 0.32, h * 0.10, w * 0.64, h * 0.30);
        ctx.restore();
        // мерцающие звёзды
        for (var i = 0; i < this.stars.length; i++) {
            var st = this.stars[i];
            var a = 0.35 + 0.55 * (0.5 + 0.5 * Math.sin(t * 1.4 + st.ph));
            ctx.fillStyle = 'rgba(238,244,255,' + a.toFixed(2) + ')';
            ctx.beginPath(); ctx.arc(st.x, st.y, st.r, 0, TAU); ctx.fill();
        }
        // тёплое свечение окна избушки
        var hx = w * 0.56, hy = h * 0.70, hs = Math.max(0.72, w / 1900);
        var wx = hx + 58 * hs, wy = hy + 56 * hs;
        var pulse = 0.72 + 0.16 * Math.sin(t * 1.3) + 0.08 * Math.sin(t * 3.7);
        var glow = ctx.createRadialGradient(wx, wy, 0, wx, wy, 190 * hs);
        glow.addColorStop(0, 'rgba(255,226,162,' + (0.32 * pulse).toFixed(3) + ')');
        glow.addColorStop(0.5, 'rgba(255,179,71,' + (0.12 * pulse).toFixed(3) + ')');
        glow.addColorStop(1, 'rgba(255,179,71,0)');
        ctx.fillStyle = glow; ctx.beginPath(); ctx.arc(wx, wy, 190 * hs, 0, TAU); ctx.fill();
        // гирлянда мигает
        var gc = ['#ffd166', '#ff8ab8', '#8fe7ff', '#b9ff9e'];
        for (var g = 0; g < 9; g++) {
            var gu = (g + 0.5) / 9;
            var gx = hx - 10 * hs + gu * 222 * hs;
            var gy = hy + 2 * hs + Math.sin(gu * Math.PI) * 22 * hs;
            var tp = 0.45 + 0.55 * Math.sin(t * 2.4 + g * 1.7);
            ctx.save();
            var bg = ctx.createRadialGradient(gx, gy, 0, gx, gy, 22 * hs);
            bg.addColorStop(0, gc[g % gc.length]); bg.addColorStop(1, 'rgba(0,0,0,0)');
            ctx.globalAlpha = 0.42 * tp; ctx.fillStyle = bg;
            ctx.beginPath(); ctx.arc(gx, gy, 22 * hs, 0, TAU); ctx.fill();
            ctx.restore();
        }
        // снегопад
        for (var i2 = 0; i2 < this.snow.length; i2++) {
            var f = this.snow[i2];
            var x = (((f.x + t * f.vx + Math.sin(t * 0.65 + f.ph) * f.drift) % (w + 30)) + (w + 30)) % (w + 30) - 15;
            var y = (((f.y + t * f.vy) % (h + 20)) + (h + 20)) % (h + 20) - 10;
            ctx.fillStyle = 'rgba(255,255,255,' + f.a.toFixed(2) + ')';
            ctx.beginPath(); ctx.arc(x, y, f.size, 0, TAU); ctx.fill();
        }
    };

    function NewYearCityScene() {}
    NewYearCityScene.prototype.init = function (w, h, dpr) {
        this.w = w; this.h = h;
        var r = mulberry32(0xC17E);
        this.snow = [];
        for (var i = 0; i < Math.min(180, Math.max(80, Math.floor(w * h / 9500))); i++) {
            this.snow.push({ x: r() * w, y: r() * h, size: 0.7 + r() * 2.3, vx: -10 - r() * 20, vy: 18 + r() * 42, ph: r() * TAU, a: 0.35 + r() * 0.5 });
        }
        this.windows = [];
        this.base = makeLayer(w, h, dpr, function (ctx) {
            var sky = ctx.createLinearGradient(0, 0, 0, h * 0.72);
            sky.addColorStop(0, '#050817'); sky.addColorStop(0.55, '#101a3e'); sky.addColorStop(1, '#2a2456');
            ctx.fillStyle = sky; ctx.fillRect(0, 0, w, h * 0.75);
            var sr = mulberry32(0xBEEF);
            for (var i = 0; i < 130; i++) {
                ctx.fillStyle = 'rgba(238,244,255,' + (0.25 + sr() * 0.6).toFixed(2) + ')';
                ctx.beginPath(); ctx.arc(sr() * w, sr() * h * 0.55, 0.6 + sr() * 1.5, 0, TAU); ctx.fill();
            }
            var groundY = h * 0.80;
            var buildings = [
                [0.04, 0.58, 0.10], [0.15, 0.50, 0.08], [0.24, 0.62, 0.11], [0.36, 0.55, 0.07],
                [0.44, 0.66, 0.10], [0.55, 0.48, 0.07], [0.63, 0.60, 0.10], [0.74, 0.52, 0.08],
                [0.83, 0.62, 0.11], [0.945, 0.54, 0.08]
            ];
            for (var b = 0; b < buildings.length; b++) {
                var bx = w * buildings[b][0], by = h * buildings[b][1], bw = w * buildings[b][2], bh = groundY + h * 0.05 - by;
                var g = ctx.createLinearGradient(0, by, 0, by + bh);
                g.addColorStop(0, '#1f2e54'); g.addColorStop(1, '#0b1226');
                ctx.fillStyle = g; ctx.fillRect(bx, by, bw, bh);
                var cols = Math.max(2, Math.floor(bw / 22));
                var rows = Math.max(3, Math.floor(bh / 26));
                for (var rr = 0; rr < rows; rr++) {
                    for (var cc = 0; cc < cols; cc++) {
                        if ((rr * 7 + cc * 3 + b * 5) % 5 === 0) continue;
                        var wx = bx + 8 + cc * (bw - 16) / cols;
                        var wy = by + 12 + rr * 24;
                        var warm = ((rr + cc + b) % 3 !== 0);
                        ctx.fillStyle = warm ? 'rgba(255,210,122,' + (0.55 + ((rr * cc + b) % 4) * 0.1).toFixed(2) + ')' : 'rgba(143,231,255,0.55)';
                        ctx.fillRect(wx, wy, 10, 14);
                    }
                }
            }
            // snow ground
            var sg = ctx.createLinearGradient(0, groundY - h * 0.05, 0, h);
            sg.addColorStop(0, '#d7e4fb'); sg.addColorStop(0.55, '#91a5cf'); sg.addColorStop(1, '#3d4f7e');
            ctx.fillStyle = sg;
            ctx.beginPath(); ctx.moveTo(0, groundY + h * 0.03);
            ctx.bezierCurveTo(w * 0.25, groundY - h * 0.03, w * 0.5, groundY + h * 0.04, w * 0.75, groundY);
            ctx.bezierCurveTo(w * 0.88, groundY - h * 0.02, w * 0.96, groundY + h * 0.02, w, groundY);
            ctx.lineTo(w, h); ctx.lineTo(0, h); ctx.closePath(); ctx.fill();
            // tree in the square
            var tx = w * 0.32, ty = h * 0.33, by2 = h * 0.87, hw = w * 0.085;
            ctx.fillStyle = '#3a2a22'; ctx.fillRect(tx - w * 0.011, by2 - h * 0.02, w * 0.022, h * 0.09);
            for (var ti = 0; ti < 4; ti++) {
                var y0 = lerp(ty, by2 - h * 0.03, ti / 4), y1 = lerp(ty, by2 - h * 0.03, (ti + 1.15) / 4);
                var hw2 = hw * (0.34 + ti * 0.23);
                ctx.fillStyle = ti % 2 ? '#1b5252' : '#174648';
                ctx.beginPath(); ctx.moveTo(tx, y0); ctx.lineTo(tx - hw2, y1); ctx.lineTo(tx + hw2, y1); ctx.closePath(); ctx.fill();
            }
            ctx.fillStyle = '#ffe08a';
            ctx.beginPath(); ctx.arc(tx, ty, h * 0.018, 0, TAU); ctx.fill();
        });
        // collect warm window positions into dynamic light array using deterministic scan
        for (var k = 0; k < 16; k++) {
            this.windows.push({
                x: w * (0.08 + ((k * 0.071) % 0.86)), y: h * (0.60 + (k % 5) * 0.035),
                ph: k * 1.7, col: k % 4 === 0 ? '#8fe7ff' : '#ffd27a'
            });
        }
        this.auroraSprite = makeSoftSprite(Math.min(560, Math.max(300, w * 0.42)), [
            [120, 170, 255, 0.15], [255, 160, 210, 0.12], [110, 230, 200, 0.12]
        ], 0xC17E, 2.4);
    };
    NewYearCityScene.prototype.draw = function (ctx, w, h, t) {
        ctx.drawImage(this.base, 0, 0, w, h);
        ctx.save(); ctx.globalCompositeOperation = 'screen';
        ctx.globalAlpha = 0.4 + 0.12 * Math.sin(t * 0.25);
        ctx.drawImage(this.auroraSprite, w * 0.12, h * 0.03, w * 0.76, h * 0.34);
        ctx.restore();
        // fireworks
        function burst(cx, cy, col, phase, scale) {
            var cycle = 3.0;
            var life = ((t + phase) % cycle) / cycle;
            if (life > 0.58) return;
            var p = life / 0.58, ease = 1 - Math.pow(1 - p, 2.2), rad = h * 0.12 * scale * ease;
            ctx.save();
            ctx.strokeStyle = col; ctx.lineWidth = 1.7; ctx.lineCap = 'round';
            ctx.globalAlpha = Math.max(0, 1 - p) * 0.92;
            for (var i = 0; i < 18; i++) {
                var a = i * TAU / 18 + phase;
                var r0 = rad * 0.35, r1 = rad * (0.82 + 0.14 * Math.sin(i * 1.7));
                ctx.beginPath();
                ctx.moveTo(cx + Math.cos(a) * r0, cy + Math.sin(a) * r0 * 0.92 + p * p * h * 0.02);
                ctx.lineTo(cx + Math.cos(a) * r1, cy + Math.sin(a) * r1 * 0.92 + p * p * h * 0.03);
                ctx.stroke();
            }
            var g = ctx.createRadialGradient(cx, cy, 0, cx, cy, rad * 0.6);
            g.addColorStop(0, col); g.addColorStop(1, 'rgba(0,0,0,0)');
            ctx.globalAlpha *= 0.2; ctx.fillStyle = g;
            ctx.beginPath(); ctx.arc(cx, cy, rad * 0.6, 0, TAU); ctx.fill();
            ctx.restore();
        }
        burst(w * 0.68, h * 0.26, '#ffd27a', 0.4, 0.95);
        burst(w * 0.84, h * 0.19, '#ff8ab8', 1.7, 0.75);
        burst(w * 0.52, h * 0.16, '#8fe7ff', 2.5, 0.8);
        // twinkling windows
        for (var k = 0; k < this.windows.length; k++) {
            var wd = this.windows[k];
            var p2 = 0.4 + 0.6 * (0.5 + 0.5 * Math.sin(t * 1.8 + wd.ph));
            ctx.save(); ctx.globalCompositeOperation = 'screen';
            var gg = ctx.createRadialGradient(wd.x, wd.y, 0, wd.x, wd.y, 16);
            gg.addColorStop(0, wd.col); gg.addColorStop(1, 'rgba(0,0,0,0)');
            ctx.globalAlpha = 0.35 * p2; ctx.fillStyle = gg;
            ctx.beginPath(); ctx.arc(wd.x, wd.y, 16, 0, TAU); ctx.fill();
            ctx.restore();
        }
        // snow
        for (var i = 0; i < this.snow.length; i++) {
            var f = this.snow[i];
            var x = (((f.x + t * f.vx + Math.sin(t * 0.6 + f.ph) * 12) % (w + 30)) + (w + 30)) % (w + 30) - 15;
            var y = (((f.y + t * f.vy) % (h + 20)) + (h + 20)) % (h + 20) - 10;
            ctx.fillStyle = 'rgba(255,255,255,' + f.a.toFixed(2) + ')';
            ctx.beginPath(); ctx.arc(x, y, f.size, 0, TAU); ctx.fill();
        }
    };

    function FireworksScene() {}
    FireworksScene.prototype.init = function (w, h, dpr) {
        this.w = w; this.h = h;
        var r = mulberry32(0xF1AE);
        this.snow = [];
        for (var i = 0; i < Math.min(170, Math.max(70, Math.floor(w * h / 10500))); i++) {
            this.snow.push({ x: r() * w, y: r() * h, size: 0.6 + r() * 2.2, vx: -9 - r() * 18, vy: 16 + r() * 38, ph: r() * TAU, a: 0.3 + r() * 0.5 });
        }
        this.base = makeLayer(w, h, dpr, function (ctx) {
            var sky = ctx.createLinearGradient(0, 0, 0, h);
            sky.addColorStop(0, '#04061a'); sky.addColorStop(0.5, '#11143a'); sky.addColorStop(1, '#1c2452');
            ctx.fillStyle = sky; ctx.fillRect(0, 0, w, h);
            var sr = mulberry32(0x4242);
            for (var i = 0; i < 150; i++) {
                ctx.fillStyle = 'rgba(236,242,255,' + (0.25 + sr() * 0.6).toFixed(2) + ')';
                ctx.beginPath(); ctx.arc(sr() * w, sr() * h * 0.55, 0.6 + sr() * 1.4, 0, TAU); ctx.fill();
            }
            // silhouette skyline and snowy ground
            var ground = h * 0.84;
            var g = ctx.createLinearGradient(0, h * 0.66, 0, h);
            g.addColorStop(0, '#0b1028'); g.addColorStop(1, '#05070f');
            ctx.fillStyle = g;
            ctx.beginPath(); ctx.moveTo(0, h * 0.72);
            ctx.lineTo(w * 0.08, h * 0.72); ctx.lineTo(w * 0.08, h * 0.64); ctx.lineTo(w * 0.16, h * 0.64);
            ctx.lineTo(w * 0.16, h * 0.74); ctx.lineTo(w * 0.27, h * 0.74); ctx.lineTo(w * 0.27, h * 0.60);
            ctx.lineTo(w * 0.35, h * 0.60); ctx.lineTo(w * 0.35, h * 0.70); ctx.lineTo(w * 0.48, h * 0.70);
            ctx.lineTo(w * 0.48, h * 0.66); ctx.lineTo(w * 0.57, h * 0.66); ctx.lineTo(w * 0.57, h * 0.74);
            ctx.lineTo(w * 0.68, h * 0.74); ctx.lineTo(w * 0.68, h * 0.61); ctx.lineTo(w * 0.76, h * 0.61);
            ctx.lineTo(w * 0.76, h * 0.72); ctx.lineTo(w * 0.88, h * 0.72); ctx.lineTo(w * 0.88, h * 0.65);
            ctx.lineTo(w * 0.96, h * 0.65); ctx.lineTo(w * 0.96, h * 0.75); ctx.lineTo(w, h * 0.75);
            ctx.lineTo(w, h); ctx.lineTo(0, h); ctx.closePath(); ctx.fill();
            var sg = ctx.createLinearGradient(0, ground - h * 0.05, 0, h);
            sg.addColorStop(0, '#c8d8f4'); sg.addColorStop(0.55, '#7f93c2'); sg.addColorStop(1, '#2e3d68');
            ctx.fillStyle = sg;
            ctx.beginPath(); ctx.moveTo(0, ground + h * 0.02);
            ctx.bezierCurveTo(w * 0.25, ground - h * 0.04, w * 0.55, ground + h * 0.04, w * 0.78, ground);
            ctx.bezierCurveTo(w * 0.9, ground - h * 0.02, w * 0.97, ground + h * 0.02, w, ground);
            ctx.lineTo(w, h); ctx.lineTo(0, h); ctx.closePath(); ctx.fill();
            // small trees silhouettes
            ctx.fillStyle = '#0a1c2c';
            function tree(x, baseY, hh, hw) {
                ctx.beginPath(); ctx.moveTo(x, baseY - hh); ctx.lineTo(x - hw, baseY); ctx.lineTo(x + hw, baseY); ctx.closePath(); ctx.fill();
            }
            tree(w * 0.08, ground + 4, h * 0.26, w * 0.045);
            tree(w * 0.14, ground - 2, h * 0.18, w * 0.032);
            tree(w * 0.91, ground + 2, h * 0.24, w * 0.042);
            tree(w * 0.86, ground - 3, h * 0.16, w * 0.028);
        });
    };
    FireworksScene.prototype.draw = function (ctx, w, h, t) {
        ctx.drawImage(this.base, 0, 0, w, h);
        var palette = ['#ffd27a', '#ff8ab8', '#8fe7ff', '#b9ff9e', '#ffb36b', '#c69bff'];
        var spots = [
            [0.20, 0.27, 0.2, 1.0], [0.40, 0.18, 1.3, 0.78], [0.62, 0.24, 0.8, 1.05],
            [0.82, 0.20, 2.0, 0.82], [0.30, 0.42, 2.6, 0.68], [0.73, 0.40, 1.7, 0.74]
        ];
        for (var s = 0; s < spots.length; s++) {
            var sp = spots[s];
            var cycle = 3.6 + (s % 3) * 0.5;
            var life = ((t * 0.9 + sp[2]) % cycle) / cycle;
            if (life > 0.62) continue;
            var p = life / 0.62;
            var ease = 1 - Math.pow(1 - p, 2.4);
            var cx = w * sp[0], cy = h * sp[1];
            var rad = h * 0.17 * sp[3] * ease;
            var col = palette[s % palette.length];
            ctx.save();
            ctx.globalCompositeOperation = 'screen';
            ctx.lineCap = 'round';
            var alpha = Math.max(0, 1 - p);
            for (var layerIdx = 0; layerIdx < 2; layerIdx++) {
                var count = layerIdx === 0 ? 22 : 14;
                var len = layerIdx === 0 ? 1.0 : 0.62;
                ctx.strokeStyle = col;
                ctx.lineWidth = layerIdx === 0 ? 2.1 : 1.2;
                ctx.globalAlpha = alpha * (layerIdx === 0 ? 0.95 : 0.65);
                for (var i = 0; i < count; i++) {
                    var a = i * TAU / count + s * 0.7 + layerIdx * 0.2;
                    var r0 = rad * (0.44 - 0.12 * p);
                    var r1 = rad * len * (0.86 + 0.14 * Math.sin(i * 2.3 + s));
                    var grav = p * p * h * 0.035;
                    ctx.beginPath();
                    ctx.moveTo(cx + Math.cos(a) * r0, cy + Math.sin(a) * r0 + grav * 0.5);
                    ctx.lineTo(cx + Math.cos(a) * r1, cy + Math.sin(a) * r1 + grav);
                    ctx.stroke();
                    if (layerIdx === 0 && i % 3 === 0) {
                        ctx.fillStyle = col;
                        ctx.globalAlpha = alpha * 0.85;
                        ctx.beginPath(); ctx.arc(cx + Math.cos(a) * r1, cy + Math.sin(a) * r1 + grav, 1.8, 0, TAU); ctx.fill();
                    }
                }
            }
            var g = ctx.createRadialGradient(cx, cy, 0, cx, cy, rad * 0.9);
            g.addColorStop(0, col); g.addColorStop(1, 'rgba(0,0,0,0)');
            ctx.globalAlpha = alpha * 0.25; ctx.fillStyle = g;
            ctx.beginPath(); ctx.arc(cx, cy, rad * 0.9, 0, TAU); ctx.fill();
            ctx.restore();
        }
        // subtle ground reflection glow
        ctx.save();
        ctx.globalCompositeOperation = 'screen';
        ctx.globalAlpha = 0.16 + 0.05 * Math.sin(t * 0.8);
        var rg = ctx.createRadialGradient(w * 0.5, h * 0.96, 0, w * 0.5, h * 0.96, w * 0.5);
        rg.addColorStop(0, 'rgba(255,210,130,0.55)'); rg.addColorStop(1, 'rgba(0,0,0,0)');
        ctx.fillStyle = rg; ctx.fillRect(0, h * 0.72, w, h * 0.28);
        ctx.restore();
        // snow
        for (var i = 0; i < this.snow.length; i++) {
            var f = this.snow[i];
            var x = (((f.x + t * f.vx + Math.sin(t * 0.6 + f.ph) * 12) % (w + 30)) + (w + 30)) % (w + 30) - 15;
            var y = (((f.y + t * f.vy) % (h + 20)) + (h + 20)) % (h + 20) - 10;
            ctx.fillStyle = 'rgba(255,255,255,' + f.a.toFixed(2) + ')';
            ctx.beginPath(); ctx.arc(x, y, f.size, 0, TAU); ctx.fill();
        }
    };

    /* ================================ ДВИЖОК =================================== */
    var sceneFactories = {
        'aurora': function () { return new AuroraScene(); },
        'mountains': function () { return new MountainsScene(); },
        'forest': function () { return new ForestScene(); },
        'ocean': function () { return new OceanScene(); },
        'sakura': function () { return new SakuraScene(); },
        'desert': function () { return new DesertScene(); },
        'meadow': function () { return new MeadowScene(); },
        'newyear': function () { return new NewYearScene(); },
        'wintertale': function () { return new WinterTaleScene(); },
        'newyearcity': function () { return new NewYearCityScene(); },
        'fireworks': function () { return new FireworksScene(); }
    };

    var canvas = null, ctx = null;
    var activeName = '', scene = null;
    var w = 0, h = 0, dpr = 1;
    var raf = 0, lastNow = 0, lastDraw = 0, startAt = 0, elapsed = 0;
    var motionOn = true;
    var resizeTimer = 0;
    var vignette = null;

    function getCanvas() {
        if (canvas) return canvas;
        canvas = document.getElementById('wallLive');
        if (canvas) ctx = canvas.getContext('2d', { alpha: false });
        return canvas;
    }

    function buildVignette() {
        vignette = makeLayer(w, h, 1, function (c) {
            var g = c.createRadialGradient(w * 0.5, h * 0.46, Math.min(w, h) * 0.25, w * 0.5, h * 0.5, Math.max(w, h) * 0.78);
            g.addColorStop(0, 'rgba(0,0,0,0)');
            g.addColorStop(0.62, 'rgba(0,0,0,0.08)');
            g.addColorStop(1, 'rgba(0,0,0,0.34)');
            c.fillStyle = g;
            c.fillRect(0, 0, w, h);
        });
    }

    function resizeScene() {
        if (!activeName) return;
        var c = getCanvas();
        if (!c) return;
        var cw = Math.max(320, c.clientWidth || window.innerWidth);
        var ch = Math.max(240, c.clientHeight || window.innerHeight);
        var d = Math.min(window.devicePixelRatio || 1, 2);
        // Ограничиваем число пикселей для стабильных 60 fps на больших экранах
        var maxPixels = 2560 * 1600;
        if (cw * ch * d * d > maxPixels) d = Math.max(1, Math.sqrt(maxPixels / (cw * ch)));
        var selected = ['aurora','ocean','sakura','desert','meadow'].indexOf(activeName) >= 0;
        if (!selected) {
            // Original scene and original synchronous initialization unchanged.
            delete c.dataset.artwork;
            var oldWall = document.getElementById('wall');
            if (oldWall) oldWall.classList.remove('wall-loading');
            releaseScene();
            w = cw; h = ch; dpr = d;
            c.width = Math.max(1, Math.round(w * dpr));
            c.height = Math.max(1, Math.round(h * dpr));
            ctx = c.getContext('2d', { alpha: false });
            buildVignette();
            var factory = sceneFactories[activeName];
            scene = factory ? factory() : null;
            if (scene) {
                try { scene.init(w, h, dpr); } catch (e) { console.error('LiveWall init failed:', activeName, e); scene = null; }
            }
            drawFrame(0, 0);
            return;
        }
        stopLoop();
        releaseScene();
        w = cw; h = ch; dpr = d;
        c.width = Math.max(1, Math.round(w * dpr));
        c.height = Math.max(1, Math.round(h * dpr));
        ctx = c.getContext('2d', { alpha: false });
        var factory = sceneFactories[activeName], name = activeName;
        var target = scene = factory ? factory() : null;
        if (!target) return;
        target._loading = true;
        var wallEl = document.getElementById('wall');
        if (wallEl) wallEl.classList.add('wall-loading');
        c.dataset.artwork = 'loading:' + name;
        loadArtwork(name, function (images) {
            if (scene !== target || activeName !== name) return;
            try {
                target._artworks = images;
                target._newArt = !!images;
                buildVignette();
                target.init(w, h, dpr);
                target._loading = false;
                c.dataset.artwork = (target._newArt ? 'v2:' : 'fallback:') + name;
            } catch (e) {
                console.error('LiveWall init failed:', name, e);
                releaseScene();
            } finally {
                target._artworks = null;
                releasePendingArt();
            }
            if (wallEl) wallEl.classList.remove('wall-loading');
            var placeholder = document.getElementById('wallImg');
            if (placeholder) placeholder.style.backgroundImage = 'none';
            drawFrame(elapsed, 0);
            if (motionOn) startLoop();
        });
    }

    function drawFrame(t, dt) {
        if (!ctx || !scene || scene._loading) return;
        ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
        ctx.globalAlpha = 1;
        ctx.globalCompositeOperation = 'source-over';
        ctx.clearRect(0, 0, w, h);
        try { scene.draw(ctx, w, h, t, dt); } catch (e) {
            if (!scene._errLogged) { scene._errLogged = true; console.error('LiveWall draw failed:', activeName, e); }
        }
        ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
        ctx.globalAlpha = 1;
        ctx.globalCompositeOperation = 'source-over';
        if (vignette) ctx.drawImage(vignette, 0, 0, w, h);
    }

    function loop(now) {
        raf = 0;
        if (!activeName || !motionOn || document.hidden) return;
        raf = requestAnimationFrame(loop);
        // Browser runs without vsync cap (for games/high-refresh screens), so
        // throttle the ambient canvas to ~60-70 fps instead of 144+/uncapped.
        if (lastDraw && now - lastDraw < 14) return;
        if (!lastNow) lastNow = now;
        var dt = Math.min(0.05, Math.max(0, (now - lastNow) / 1000));
        lastNow = now;
        lastDraw = now;
        elapsed += dt;
        drawFrame(elapsed, dt);
    }

    function startLoop() {
        if (raf || !activeName || (scene && scene._loading) || !motionOn || document.hidden) return;
        lastNow = 0;
        lastDraw = 0;
        raf = requestAnimationFrame(loop);
    }
    function stopLoop() {
        if (raf) cancelAnimationFrame(raf);
        raf = 0;
    }

    function restartIfSameSize() {
        var c = getCanvas();
        if (!c) return true;
        var cw = Math.max(320, c.clientWidth || window.innerWidth);
        var ch = Math.max(240, c.clientHeight || window.innerHeight);
        return Math.abs(cw - w) > 1 || Math.abs(ch - h) > 1;
    }

    function start(name, motion) {
        if (!sceneFactories[name]) { stop(); return false; }
        var motionNext = motion !== false;
        if (activeName === name && scene) {
            motionOn = motionNext;
            if (motionOn) startLoop(); else { stopLoop(); drawFrame(elapsed, 0); }
            return true;
        }
        stopLoop();
        activeName = name;
        motionOn = motionNext;
        elapsed = 0;
        resizeScene();
        if (!scene) return false;
        if (motionOn) startLoop(); else drawFrame(0, 0);
        return true;
    }

    function stop() {
        stopLoop();
        activeName = '';
        releaseScene();
        if (resizeTimer) { clearTimeout(resizeTimer); resizeTimer = 0; }
        if (canvas) { releaseSurface(canvas); delete canvas.dataset.artwork; }
        var wallEl = document.getElementById('wall'); if (wallEl) wallEl.classList.remove('wall-loading');
    }

    function setMotion(m) {
        m = m !== false;
        if (motionOn === m) return;
        motionOn = m;
        if (!activeName) return;
        if (motionOn) startLoop();
        else { stopLoop(); drawFrame(elapsed, 0); }
    }

    function onResize() {
        if (!activeName) return;
        if (resizeTimer) clearTimeout(resizeTimer);
        resizeTimer = setTimeout(function () {
            resizeTimer = 0;
            if (!activeName) return;
            if (!restartIfSameSize()) return;
            var keep = elapsed;
            resizeScene();
            elapsed = keep;
            if (motionOn) { lastNow = 0; lastDraw = 0; startLoop(); } else drawFrame(elapsed, 0);
        }, 120);
    }

    document.addEventListener('visibilitychange', function () {
        if (!activeName) return;
        if (document.hidden) { stopLoop(); }
        else if (motionOn) { lastNow = 0; lastDraw = 0; startLoop(); }
        else drawFrame(elapsed, 0);
    });
    window.addEventListener('resize', onResize, { passive: true });
    window.addEventListener('orientationchange', onResize, { passive: true });

    window.LiveWall = {
        start: start,
        stop: stop,
        setMotion: setMotion,
        names: Object.keys(sceneFactories),
        active: function () { return activeName; },
        debugInfo: function () { return { name: activeName, w: w, h: h, dpr: dpr, hasScene: !!scene, artwork: canvas ? (canvas.dataset.artwork || null) : null, motion: motionOn, looping: !!raf }; }
    };
})();
