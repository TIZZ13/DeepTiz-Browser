/* DeepTiz Browser — fingerprint farbling (Canvas / WebGL / Audio / navigator / timezone) */
(function () {
    'use strict';

    var CFG = /*__CONFIG__*/;
    if (!/^https?:$/.test(location.protocol)) return;

    var host = (location.hostname || '').toLowerCase();
    var path = location.pathname || '';
    // Captcha/challenge and strict login hosts skip fingerprint farbling, but
    // WebRTC blocking below must still run everywhere (e.g. Twitch).
    var skipFp = /(captcha|recaptcha|hcaptcha|turnstile|arkose|funcaptcha|geetest|challenge-platform|challenges\.cloudflare\.com|yandexcloud\.net)/i.test(host) ||
        /(captcha|recaptcha|hcaptcha|turnstile|arkose|funcaptcha|geetest|challenge-platform|\/cdn-cgi\/challenge-platform|\/sorry(\/|$))/i.test(path) ||
        /(^|\.)(accounts\.google|accounts\.youtube|consent\.google|consent\.youtube|myaccount\.google|gds\.google|ogs\.google)\./i.test(host) ||
        /(^|\.)(twitch\.tv|twitchcdn\.net|ttvnw\.net|twitchsvc\.net|twitch\.com)$/i.test(host);

    var SEED = (CFG.seed >>> 0) || 1337;

    function mix(a, b) {
        a = a | 0; b = b | 0;
        var h = (a ^ (b >>> 16)) | 0;
        h = Math.imul(h ^ (h >>> 15), 0x2c1b3c6d);
        h = Math.imul(h ^ (h >>> 12), 0x297a2d39);
        return (h ^ (h >>> 15)) >>> 0;
    }
    function hashStr(s) {
        var h = 2166136261 >>> 0;
        for (var i = 0; i < s.length; i++) {
            h ^= s.charCodeAt(i);
            h = Math.imul(h, 16777619) >>> 0;
        }
        return h >>> 0;
    }
    function etld1(h) {
        var parts = h.split('.');
        if (parts.length <= 2) return h;
        var last2 = parts[parts.length - 2] + '.' + parts[parts.length - 1];
        if (/^(co|com|org|net|gov|edu|ac|mil|sch)\.[a-z]{2,3}$/.test(last2) && parts.length >= 3)
            return parts[parts.length - 3] + '.' + last2;
        return last2;
    }
    function def(obj, prop, value, writable) {
        try {
            Object.defineProperty(obj, prop, {
                value: value, configurable: true, enumerable: false, writable: !!writable
            });
        } catch (e) {}
    }
    // Wrap native functions in Proxy objects so they still look native to
    // Function.prototype.toString / anti-bot integrity checks.
    function wrapFn(orig, impl) {
        if (typeof orig !== 'function') return impl;
        try {
            return new Proxy(orig, {
                apply: function (target, thisArg, args) { return impl(target, thisArg, args); }
            });
        } catch (e) { return impl; }
    }
    function spoofGetter(proto, name, valueFn) {
        try {
            var d = Object.getOwnPropertyDescriptor(proto, name);
            if (d && typeof d.get === 'function') {
                var g = wrapFn(d.get, function (target, self, args) { return valueFn.call(self); });
                Object.defineProperty(proto, name, {
                    get: g, configurable: true, enumerable: !!d.enumerable
                });
                return;
            }
        } catch (e) {}
        try {
            var v = valueFn.call(navigator);
            Object.defineProperty(proto, name, {
                get: function () { return v; }, configurable: true, enumerable: true
            });
        } catch (e2) {}
    }

    var siteSeed = mix(SEED, hashStr(etld1(host)));

    // Deterministic per-site farbling of 8-bit RGBA/RGB pixels.
    // Coordinates are absolute canvas coordinates, so cropping a canvas or reading it
    // in a different order yields the same pixel values.
    function farbleBytes(data, w, h, ox, oy, stride, channels) {
        if (!data || !w || !h) return;
        var total = w * h;
        if (total > 16777216) return;
        ox = ox | 0; oy = oy | 0;
        for (var y = 0; y < h; y++) {
            var row = Math.imul((oy + y) | 0, 0x85ebca6b) ^ Math.imul((oy + y + 0x7f4a7c15) | 0, 0xc2b2ae35);
            for (var x = 0; x < w; x++) {
                var rx = (ox + x) | 0;
                var hv = (siteSeed ^ Math.imul(rx + 0x9e3779b1, 0x85ebca6b) ^ row) | 0;
                hv = Math.imul(hv ^ (hv >>> 15), 0x2c1b3c6d);
                hv = Math.imul(hv ^ (hv >>> 12), 0x297a2d39);
                hv = (hv ^ (hv >>> 15)) | 0;
                if ((hv & 3) !== 0) continue; // ~25% of pixels, deterministic by coordinate
                var idx = (y * w + x) * stride;
                var ch = (hv >>> 2) % channels;
                var val = data[idx + ch];
                if (val > 0 && val < 255) {
                    data[idx + ch] = val + (((hv >>> 8) & 1) ? 1 : -1);
                }
            }
        }
    }

    // ---- WebRTC (optional) -------------------------------------------------
    if (CFG.noWebRtc) {
        try {
            function FakeRTCDataChannel() {
                this.readyState = 'closed'; this.label = ''; this.ordered = true; this.binaryType = 'arraybuffer';
                this.onopen = null; this.onclose = null; this.onmessage = null; this.onerror = null;
            }
            FakeRTCDataChannel.prototype.close = function () {};
            FakeRTCDataChannel.prototype.send = function () {};
            function FakeRTCPeerConnection() {
                if (!(this instanceof FakeRTCPeerConnection)) return new FakeRTCPeerConnection();
                this.localDescription = null; this.remoteDescription = null;
                this.currentLocalDescription = null; this.currentRemoteDescription = null;
                this.pendingLocalDescription = null; this.pendingRemoteDescription = null;
                this.iceConnectionState = 'new'; this.iceGatheringState = 'complete';
                this.connectionState = 'new'; this.signalingState = 'stable';
                this.onicecandidate = null; this.onicecandidateerror = null;
                this.oniceconnectionstatechange = null; this.onconnectionstatechange = null;
                this.onicegatheringstatechange = null; this.onnegotiationneeded = null;
                this.onsignalingstatechange = null; this.ondatachannel = null; this.ontrack = null;
            }
            var rtcP = FakeRTCPeerConnection.prototype;
            rtcP.createOffer = function () { return Promise.resolve({ type: 'offer', sdp: 'v=0\r\n' }); };
            rtcP.createAnswer = function () { return Promise.resolve({ type: 'answer', sdp: 'v=0\r\n' }); };
            rtcP.setLocalDescription = function (d) { this.localDescription = d || null; return Promise.resolve(); };
            rtcP.setRemoteDescription = function (d) { this.remoteDescription = d || null; return Promise.resolve(); };
            rtcP.addIceCandidate = function () { return Promise.resolve(); };
            rtcP.addTrack = function () { return { kind: '', id: '', enabled: false, muted: true, getSettings: function () { return {}; } }; };
            rtcP.addTransceiver = function () { return { direction: 'inactive', stop: function () {}, setCodecPreferences: function () {} }; };
            rtcP.removeTrack = function () {};
            rtcP.createDataChannel = function () { return new FakeRTCDataChannel(); };
            rtcP.close = function () { this.connectionState = 'closed'; this.iceConnectionState = 'closed'; this.signalingState = 'closed'; };
            rtcP.getStats = function () { return Promise.resolve(new Map()); };
            rtcP.getSenders = function () { return []; };
            rtcP.getReceivers = function () { return []; };
            rtcP.getTransceivers = function () { return []; };
            rtcP.restartIce = function () {};
            rtcP.setConfiguration = function () {};
            rtcP.addEventListener = function () {};
            rtcP.removeEventListener = function () {};
            rtcP.dispatchEvent = function () { return false; };
            var nativeRtc = window.RTCPeerConnection;
            if (nativeRtc && nativeRtc.generateCertificate) {
                FakeRTCPeerConnection.generateCertificate = nativeRtc.generateCertificate.bind(nativeRtc);
            }
            ['RTCPeerConnection', 'webkitRTCPeerConnection', 'mozRTCPeerConnection'].forEach(function (k) {
                try { Object.defineProperty(window, k, { value: FakeRTCPeerConnection, writable: true, configurable: true }); } catch (e) {}
            });
            try { Object.defineProperty(window, 'RTCDataChannel', { value: FakeRTCDataChannel, writable: true, configurable: true }); } catch (e) {}
        } catch (e) {}
    }
    if (!CFG.antiFp || skipFp) return;

    // ---- Navigator basics (stable within a session, random between sessions) --
    var hwChoices = [4, 6, 8, 12, 16];
    var memChoices = [4, 8];
    var hwVal = hwChoices[mix(SEED, 0x51) % hwChoices.length];
    var memVal = memChoices[mix(SEED, 0x52) % memChoices.length];
    spoofGetter(Navigator.prototype, 'hardwareConcurrency', function () { return hwVal; });
    spoofGetter(Navigator.prototype, 'deviceMemory', function () { return memVal; });
    spoofGetter(Navigator.prototype, 'maxTouchPoints', function () { return 0; });
    spoofGetter(Navigator.prototype, 'language', function () { return 'en-US'; });
    spoofGetter(Navigator.prototype, 'languages', function () { return ['en-US', 'en']; });
    spoofGetter(Navigator.prototype, 'doNotTrack', function () { return '1'; });
    spoofGetter(Navigator.prototype, 'globalPrivacyControl', function () { return true; });
    // navigator.webdriver is already false in Chromium outside automation.
    try { delete Navigator.prototype.getBattery; } catch (e) {}
    try { delete Navigator.prototype.connection; } catch (e) {}

    // ---- Canvas 2D ---------------------------------------------------------
    var origGetImageData = CanvasRenderingContext2D.prototype.getImageData;
    var origToDataURL = HTMLCanvasElement.prototype.toDataURL;
    var origToBlob = HTMLCanvasElement.prototype.toBlob;

    function patchCanvasGetImageData(proto, isOffscreen) {
        if (!proto || !proto.getImageData) return;
        var orig = proto.getImageData;
        proto.getImageData = wrapFn(orig, function (target, self, args) {
            var res = target.apply(self, args);
            try {
                var sx = args[0], sy = args[1], sw = args[2], sh = args[3];
                if (res && res.data && sw > 0 && sh > 0) {
                    farbleBytes(res.data, sw | 0, sh | 0, sx | 0, sy | 0, 4, 3);
                }
            } catch (e) {}
            return res;
        });
    }
    patchCanvasGetImageData(CanvasRenderingContext2D.prototype, false);
    if (typeof OffscreenCanvasRenderingContext2D !== 'undefined') {
        patchCanvasGetImageData(OffscreenCanvasRenderingContext2D.prototype, true);
    }

    function noisyCopy(canvas) {
        try {
            var w = canvas.width | 0, h = canvas.height | 0;
            if (!w || !h || w * h > 16777216) return null;
            var tmp = document.createElement('canvas');
            tmp.width = w; tmp.height = h;
            var tctx = tmp.getContext('2d');
            if (!tctx) return null;
            tctx.drawImage(canvas, 0, 0);
            var img = origGetImageData.call(tctx, 0, 0, w, h);
            farbleBytes(img.data, w, h, 0, 0, 4, 3);
            tctx.putImageData(img, 0, 0);
            return tmp;
        } catch (e) {
            return null;
        }
    }
    HTMLCanvasElement.prototype.toDataURL = wrapFn(origToDataURL, function (target, self, args) {
        try {
            var tmp = noisyCopy(self);
            if (tmp) return target.apply(tmp, args);
        } catch (e) {}
        return target.apply(self, args);
    });
    HTMLCanvasElement.prototype.toBlob = wrapFn(origToBlob, function (target, self, args) {
        try {
            var tmp = noisyCopy(self);
            if (tmp) return target.apply(tmp, args);
        } catch (e) {}
        return target.apply(self, args);
    });

    // ---- WebGL -------------------------------------------------------------
    var platform = String(CFG.platform || 'Linux');
    var VENDORS, RENDERERS;
    if (platform === 'Windows') {
        // Real Windows Chrome exposes ANGLE / D3D11 renderer strings. Using Mesa
        // strings here makes Windows look inconsistent and Google sign-in rejects
        // the browser as insecure.
        VENDORS = [
            'Google Inc. (NVIDIA)', 'Google Inc. (NVIDIA)',
            'Google Inc. (Intel)', 'Google Inc. (AMD)'
        ];
        RENDERERS = [
            'ANGLE (NVIDIA, NVIDIA GeForce RTX 3060 Direct3D11 vs_5_0 ps_5_0, D3D11)',
            'ANGLE (NVIDIA, NVIDIA GeForce GTX 1660 SUPER Direct3D11 vs_5_0 ps_5_0, D3D11)',
            'ANGLE (Intel, Intel(R) Iris(R) Xe Graphics Direct3D11 vs_5_0 ps_5_0, D3D11)',
            'ANGLE (AMD, AMD Radeon RX 580 Series Direct3D11 vs_5_0 ps_5_0, D3D11)'
        ];
    } else if (platform === 'macOS') {
        VENDORS = ['Apple Inc.', 'Apple Inc.', 'Apple Inc.', 'Apple Inc.'];
        RENDERERS = [
            'Apple GPU',
            'Apple M1',
            'Apple M2',
            'Apple M3'
        ];
    } else {
        VENDORS = ['Mesa', 'Mesa', 'Mesa', 'Mesa'];
        RENDERERS = [
            'Mesa Intel(R) UHD Graphics 620 (CML GT2)',
            'Mesa Intel(R) Iris(R) Xe Graphics (TGL GT2)',
            'Mesa Intel(R) HD Graphics 630 (KBL GT2)',
            'Mesa AMD Radeon RX 580 (POLARIS10, DRM 3.49)'
        ];
    }
    var glIndex = mix(SEED, 0x57) % RENDERERS.length;
    var glVendor = VENDORS[glIndex];
    var glRenderer = RENDERERS[glIndex];
    var glPatched = (typeof WeakSet === 'function') ? new WeakSet() : null;
    function patchGL(proto) {
        if (!proto) return;
        if (glPatched) {
            if (glPatched.has(proto)) return;
            glPatched.add(proto);
        } else if (proto.__dtGlPatched) return;
        var origGP = proto.getParameter;
        if (origGP) {
            proto.getParameter = wrapFn(origGP, function (target, self, args) {
                var p = args[0];
                try {
                    if (p === 0x9245) return glVendor;
                    if (p === 0x9246) return glRenderer;
                } catch (e) {}
                return target.apply(self, args);
            });
        }
        var origRP = proto.readPixels;
        if (origRP) {
            proto.readPixels = wrapFn(origRP, function (target, self, args) {
                var r = target.apply(self, args);
                try {
                    var x = args[0], y = args[1], w = args[2], h = args[3], format = args[4], type = args[5], pixels = args[6];
                    if (pixels && type === 0x1401 && format === 0x1908 && w > 0 && h > 0) {
                        var arr;
                        if (pixels instanceof Uint8Array) arr = pixels;
                        else if (pixels instanceof ArrayBuffer) arr = new Uint8Array(pixels);
                        else if (pixels.buffer) arr = new Uint8Array(pixels.buffer, pixels.byteOffset || 0, pixels.byteLength || pixels.length);
                        if (arr) farbleBytes(arr, w | 0, h | 0, x | 0, y | 0, 4, 3);
                    }
                } catch (e) {}
                return r;
            });
        }
        if (!glPatched) { try { proto.__dtGlPatched = true; } catch (e) {} }
    }
    patchGL(window.WebGLRenderingContext && WebGLRenderingContext.prototype);
    patchGL(window.WebGL2RenderingContext && WebGL2RenderingContext.prototype);

    // ---- AudioBuffer -------------------------------------------------------
    if (window.AudioBuffer && AudioBuffer.prototype.getChannelData) {
        var origChannelData = AudioBuffer.prototype.getChannelData;
        var audioSeen = (typeof WeakSet === 'function') ? new WeakSet() : null;
        AudioBuffer.prototype.getChannelData = wrapFn(origChannelData, function (target, self, args) {
            var arr = target.apply(self, args);
            try {
                var channel = args[0];
                if (arr && !(audioSeen && audioSeen.has(arr))) {
                    if (audioSeen) audioSeen.add(arr);
                    var len = Math.min(arr.length, 48000);
                    var base = mix(siteSeed, 0x9a71c3d5 ^ (channel | 0));
                    for (var i = 0; i < len; i++) {
                        var hv = (base + Math.imul(i + 1, 0x9e3779b1)) | 0;
                        hv ^= hv >>> 15; hv = Math.imul(hv, 0x2c1b3c6d);
                        hv ^= hv >>> 12; hv = Math.imul(hv, 0x297a2d39);
                        hv ^= hv >>> 15;
                        if (arr[i] === arr[i]) arr[i] = arr[i] + (((hv >>> 8) & 0xffff) / 65536 - 0.5) * 4e-7;
                    }
                }
            } catch (e) {}
            return arr;
        });
    }

    // ---- Timezone -> UTC ---------------------------------------------------
    try {
        var origOffset = Date.prototype.getTimezoneOffset;
        Date.prototype.getTimezoneOffset = wrapFn(origOffset, function () { return 0; });
        var utcGetters = {
            getFullYear: 'getUTCFullYear', getMonth: 'getUTCMonth', getDate: 'getUTCDate',
            getDay: 'getUTCDay', getHours: 'getUTCHours', getMinutes: 'getUTCMinutes',
            getSeconds: 'getUTCSeconds', getMilliseconds: 'getUTCMilliseconds'
        };
        Object.keys(utcGetters).forEach(function (localName) {
            var utcName = utcGetters[localName];
            var origLocal = Date.prototype[localName];
            Date.prototype[localName] = wrapFn(origLocal, function (target, self, args) {
                return Date.prototype[utcName].apply(self, args);
            });
        });
        var origGetYear = Date.prototype.getYear;
        Date.prototype.getYear = wrapFn(origGetYear, function (target, self, args) {
            var v = Date.prototype.getUTCFullYear.call(self);
            return v - 1900;
        });
    } catch (e) {}
    try {
        if (window.Intl && Intl.DateTimeFormat) {
            var OrigDTF = Intl.DateTimeFormat;
            var withUtc = function (args) {
                var out = Array.prototype.slice.call(args);
                var opts = out[1];
                if (!opts || typeof opts !== 'object') opts = {};
                var copy = {};
                for (var k in opts) { try { copy[k] = opts[k]; } catch (e) {} }
                copy.timeZone = 'UTC';
                out[1] = copy;
                return out;
            };
            var DTFProxy = new Proxy(OrigDTF, {
                construct: function (target, args, newTarget) {
                    return Reflect.construct(target, withUtc(args), newTarget);
                },
                apply: function (target, thisArg, args) {
                    return Reflect.apply(target, thisArg, withUtc(args));
                }
            });
            // Preserve static helper supportedLocalesOf and prototype link.
            Intl.DateTimeFormat = DTFProxy;
        }
    } catch (e) {}
})();
