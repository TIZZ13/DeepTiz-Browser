(function () {
    'use strict';
    var proto = location.protocol;
    if (proto !== 'http:' && proto !== 'https:') return;
    if (/https?:$/i.test(location.protocol)) {
        var _h = (location.hostname || '').toLowerCase();
        var _p = (location.pathname || '').toLowerCase();
        if (/(captcha|recaptcha|hcaptcha|turnstile|arkose|funcaptcha|geetest|challenge-platform|challenges\.cloudflare\.com|yandexcloud\.net)/i.test(_h) ||
            /(captcha|recaptcha|hcaptcha|turnstile|arkose|funcaptcha|geetest|challenge-platform|\/cdn-cgi\/challenge-platform|\/sorry(\/|$))/i.test(_p)) return;
    }
    var CFG = /*__CONFIG__*/;
    var major = String(CFG.major || '140');
    var full = String(CFG.fullVersion || (major + '.0.0.0'));
    var platform = String(CFG.platform || 'Linux');
    var platformVersion = String(CFG.platformVersion || '10.0.0');

    /* ---------- Native-looking Function.prototype.toString ---------- */
    var nativeToString = Function.prototype.toString;
    var fakeNative = new WeakMap();

    function markNative(fn, label) {
        try { fakeNative.set(fn, 'function ' + label + '() { [native code] }'); } catch (e) {}
        return fn;
    }

    var patchedToString = function toString() {
        if (fakeNative.has(this)) return fakeNative.get(this);
        return nativeToString.call(this);
    };
    fakeNative.set(patchedToString, 'function toString() { [native code] }');
    try {
        Object.defineProperty(patchedToString, 'name', { value: 'toString', configurable: true });
        Object.defineProperty(Function.prototype, 'toString', {
            value: patchedToString, writable: true, configurable: true, enumerable: false
        });
    } catch (e) {}

    function def(obj, name, value, enumerable) {
        try {
            Object.defineProperty(obj, name, {
                value: value, writable: true, configurable: true, enumerable: !!enumerable
            });
        } catch (e) {
            try { obj[name] = value; } catch (e2) {}
        }
    }

    function getter(obj, name, fn) {
        try {
            markNative(fn, 'get ' + name);
            try { Object.defineProperty(fn, 'name', { value: 'get ' + name, configurable: true }); } catch (e) {}
            Object.defineProperty(obj, name, { get: fn, configurable: true, enumerable: true });
        } catch (e) {}
    }

    function nativeMethod(obj, name, fn) {
        try {
            markNative(fn, name);
            def(obj, name, fn, false);
        } catch (e) {}
    }

    function makeIterable(arr, length) {
        try {
            nativeMethod(arr, Symbol.iterator, function values() {
                var i = 0, self = this;
                return {
                    next: function () {
                        if (i < length) return { value: self[i++], done: false };
                        return { value: undefined, done: true };
                    }
                };
            });
        } catch (e) {}
    }

    /* ---------- PDF viewer plugins (Chrome ships a built-in PDF plugin) ---------- */
    try {
        var pluginNames = ['PDF Viewer', 'Chrome PDF Viewer', 'Chromium PDF Viewer', 'Microsoft Edge PDF Viewer', 'WebKit built-in PDF'];
        var pluginList = [];
        for (var i = 0; i < pluginNames.length; i++) {
            var mime = (typeof MimeType !== 'undefined' && MimeType.prototype)
                           ? Object.create(MimeType.prototype) : {};
            mime.type = 'application/pdf';
            mime.suffixes = 'pdf';
            mime.description = 'Portable Document Format';
            var plugin = (typeof Plugin !== 'undefined' && Plugin.prototype)
                             ? Object.create(Plugin.prototype) : {};
            plugin.name = pluginNames[i];
            plugin.filename = 'internal-pdf-viewer';
            plugin.description = 'Portable Document Format';
            plugin.length = 1;
            plugin[0] = mime;
            nativeMethod(plugin, 'item', function (idx) { return idx === 0 ? this[0] : null; });
            nativeMethod(plugin, 'namedItem', function (n) { return n === 'application/pdf' ? this[0] : null; });
            mime.enabledPlugin = plugin;
            pluginList.push(plugin);
        }

        var plugins = (typeof PluginArray !== 'undefined' && PluginArray.prototype)
                          ? Object.create(PluginArray.prototype) : {};
        plugins.length = pluginList.length;
        for (var i2 = 0; i2 < pluginList.length; i2++) {
            plugins[i2] = pluginList[i2];
            plugins[pluginList[i2].name] = pluginList[i2];
        }
        nativeMethod(plugins, 'item', function (idx) { return this[idx] || null; });
        nativeMethod(plugins, 'namedItem', function (n) { return this[n] || null; });
        nativeMethod(plugins, 'refresh', function () {});
        makeIterable(plugins, pluginList.length);

        var mimes = (typeof MimeTypeArray !== 'undefined' && MimeTypeArray.prototype)
                        ? Object.create(MimeTypeArray.prototype) : {};
        mimes.length = 1;
        mimes[0] = pluginList[0][0];
        mimes['application/pdf'] = pluginList[0][0];
        nativeMethod(mimes, 'item', function (idx) { return this[idx] || null; });
        nativeMethod(mimes, 'namedItem', function (n) { return this[n] || null; });
        makeIterable(mimes, 1);

        getter(Navigator.prototype, 'plugins', function () { return plugins; });
        getter(Navigator.prototype, 'mimeTypes', function () { return mimes; });
        getter(Navigator.prototype, 'pdfViewerEnabled', function () { return true; });
    } catch (e) {}

    /* ---------- window.chrome runtime object ---------- */
    try {
        var chromeObj = window.chrome || {};
        if (!chromeObj.runtime) {
            var startTime = (window.performance && performance.timing && performance.timing.navigationStart) || Date.now();
            var nowSec = function () { return (Date.now() - startTime) / 1000; };
            def(chromeObj, 'app', {
                isInstalled: false,
                InstallState: { DISABLED: 'disabled', INSTALLED: 'installed', NOT_INSTALLED: 'not_installed' },
                RunningState: { CANNOT_RUN: 'cannot_run', READY_TO_RUN: 'ready_to_run', RUNNING: 'running' },
                getDetails: markNative(function getDetails() { return null; }, 'getDetails'),
                getIsInstalled: markNative(function getIsInstalled() { return false; }, 'getIsInstalled')
            }, true);
            def(chromeObj, 'runtime', {
                OnInstalledReason: {
                    CHROME_UPDATE: 'chrome_update', INSTALL: 'install',
                    SHARED_MODULE_UPDATE: 'shared_module_update', UPDATE: 'update'
                },
                OnRestartRequiredReason: { APP_UPDATE: 'app_update', OS_UPDATE: 'os_update', PERIODIC: 'periodic' },
                PlatformArch: { ARM: 'arm', ARM64: 'arm64', MIPS: 'mips', MIPS64: 'mips64', X86_32: 'x86-32', X86_64: 'x86-64' },
                PlatformNaclArch: { ARM: 'arm', MIPS: 'mips', MIPS64: 'mips64', X86_32: 'x86-32', X86_64: 'x86-64' },
                PlatformOs: { ANDROID: 'android', CROS: 'cros', LINUX: 'linux', MAC: 'mac', OPENBSD: 'openbsd', WIN: 'win' },
                RequestUpdateCheckStatus: { NO_UPDATE: 'no_update', THROTTLED: 'throttled', UPDATE_AVAILABLE: 'update_available' },
                connect: markNative(function connect() {
                    return {
                        onDisconnect: { addListener: function () {} },
                        onMessage: { addListener: function () {} },
                        postMessage: function () {},
                        disconnect: function () {}
                    };
                }, 'connect'),
                sendMessage: markNative(function sendMessage() {}, 'sendMessage')
            }, true);
            def(chromeObj, 'csi', markNative(function csi() {
                var t = Date.now();
                return { onloadT: t, startE: startTime, pageT: nowSec(), tran: 15 };
            }, 'csi'), true);
            def(chromeObj, 'loadTimes', markNative(function loadTimes() {
                var t = nowSec();
                return {
                    commitLoadTime: t, connectionInfo: 'h2', finishDocumentLoadTime: t, finishLoadTime: t,
                    firstPaintAfterLoadTime: 0, firstPaintTime: t, navigationType: 'Other',
                    npnNegotiatedProtocol: 'h2', requestTime: t, startLoadTime: t,
                    wasAlternateProtocolAvailable: false, wasFetchedViaSpdy: true, wasNpnNegotiated: true
                };
            }, 'loadTimes'), true);
            if (!window.chrome || window.chrome !== chromeObj) def(window, 'chrome', chromeObj, false);
        }
    } catch (e) {}

    /* ---------- navigator.userAgentData with Chrome brand ---------- */
    try {
        var brands = [
            { brand: 'Not=A?Brand', version: '24' },
            { brand: 'Google Chrome', version: major },
            { brand: 'Chromium', version: major }
        ];
        var fullList = [
            { brand: 'Not=A?Brand', version: '24.0.0.0' },
            { brand: 'Google Chrome', version: full },
            { brand: 'Chromium', version: full }
        ];
        var high = {
            fullVersion: full,
            platformVersion: platformVersion,
            architecture: 'x86',
            bitness: '64',
            model: '',
            wow64: false,
            formFactors: ['Desktop']
        };
        var uad = (typeof NavigatorUAData !== 'undefined' && NavigatorUAData.prototype)
                      ? Object.create(NavigatorUAData.prototype) : {};
        def(uad, 'brands', brands, true);
        def(uad, 'mobile', false, true);
        def(uad, 'platform', platform, true);
        nativeMethod(uad, 'getHighEntropyValues', function getHighEntropyValues(hints) {
            var out = {
                brands: brands, mobile: false, platform: platform,
                platformVersion: high.platformVersion, architecture: high.architecture,
                bitness: high.bitness, model: high.model, uaFullVersion: high.fullVersion,
                fullVersionList: fullList, wow64: false
            };
            try {
                if (!hints || !hints.length || hints.indexOf('formFactors') >= 0) out.formFactors = high.formFactors;
            } catch (e) {}
            return Promise.resolve(out);
        });
        nativeMethod(uad, 'toJSON', function toJSON() {
            return { brands: brands, mobile: false, platform: platform };
        });
        getter(Navigator.prototype, 'userAgentData', function () { return uad; });
    } catch (e) {}
})();
