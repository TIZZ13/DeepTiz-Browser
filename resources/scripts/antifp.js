(function () {
  'use strict';
  var CFG = /*__CONFIG__*/;
  var __proto = location.protocol;
  if (__proto !== 'http:' && __proto !== 'https:') return;
  var __h = (location.hostname || '').toLowerCase();
  var __p = (location.pathname || '').toLowerCase();
  if (__h.indexOf('captcha') >= 0 || __h.indexOf('recaptcha') >= 0 || __p.indexOf('captcha') >= 0 || __p.indexOf('sorry') >= 0) return;
  var seed = (CFG.seed >>> 0) || 1337;

  function rand(i) {
    var x = (seed + Math.imul(i + 1, 2654435761)) >>> 0;
    x ^= x >>> 16;
    x = Math.imul(x, 2246822507);
    x ^= x >>> 13;
    x = Math.imul(x, 3266489909);
    x ^= x >>> 16;
    return (x >>> 0) / 4294967296;
  }

  function def(obj, name, value, writable) {
    try {
      Object.defineProperty(obj, name, {
        value: value,
        writable: writable !== false,
        configurable: true,
        enumerable: false
      });
    } catch (e) {}
  }

  /* ---------- WebRTC IP leak protection ---------- */
  if (CFG.noWebRtc) {
    try {
      def(window, 'RTCPeerConnection', undefined, true);
      def(window, 'webkitRTCPeerConnection', undefined, true);
      def(window, 'mozRTCPeerConnection', undefined, true);
      def(window, 'RTCDataChannel', undefined, true);
    } catch (e) {}
  }

  if (!CFG.antiFp) return;

  /* ---------- Navigator identity ---------- */
  try {
    def(Navigator.prototype, 'hardwareConcurrency', 8);
    def(Navigator.prototype, 'deviceMemory', 8);
    def(Navigator.prototype, 'maxTouchPoints', 0);
    def(Navigator.prototype, 'language', 'en-US');
    def(Navigator.prototype, 'languages', Object.freeze(['en-US', 'en']));
    def(Navigator.prototype, 'doNotTrack', '1');
    def(Navigator.prototype, 'globalPrivacyControl', true);
    def(Navigator.prototype, 'webdriver', false);
    try { delete Navigator.prototype.getBattery; } catch (e) {}
    try {
      if (navigator.getBattery) def(Navigator.prototype, 'getBattery', undefined);
    } catch (e) {}
    try {
      def(Navigator.prototype, 'connection', undefined);
    } catch (e) {}
  } catch (e) {}

  /* ---------- Canvas farbling ---------- */
  try {
    var origGetImageData = CanvasRenderingContext2D.prototype.getImageData;
    var origToDataURL = HTMLCanvasElement.prototype.toDataURL;
    var origToBlob = HTMLCanvasElement.prototype.toBlob;

    function farblePixels(data, salt) {
      if (!data || !data.length) return;
      var len = data.length;
      var step = 4 * (1 + Math.floor(rand(salt) * 3));
      var counter = salt * 97;
      for (var i = 0; i < len; i += step) {
        if ((i & 3) === 3) continue;
        var r = rand(counter++);
        if (r < 0.45) continue;
        var delta = (r < 0.72) ? 1 : -1;
        var v = data[i] + delta;
        data[i] = v < 0 ? 0 : (v > 255 ? 255 : v);
      }
    }

    var getImageDataPatched = function (sx, sy, sw, sh, settings) {
      var result = origGetImageData.apply(this, arguments);
      try {
        if (result && result.data && sw * sh > 0) {
          farblePixels(result.data, (sx + 17) * 31 + (sy + 7) * 13 + sw + sh);
        }
      } catch (e) {}
      return result;
    };
    CanvasRenderingContext2D.prototype.getImageData = getImageDataPatched;
    if (window.OffscreenCanvasRenderingContext2D) {
      try {
        var origOffGet = OffscreenCanvasRenderingContext2D.prototype.getImageData;
        OffscreenCanvasRenderingContext2D.prototype.getImageData = function () {
          var r = origOffGet.apply(this, arguments);
          try {
            if (r && r.data) farblePixels(r.data, arguments[2] * 3 + arguments[3] + 5);
          } catch (e) {}
          return r;
        };
      } catch (e) {}
    }

    function noisyCopy(canvas) {
      var w = canvas.width, h = canvas.height;
      if (!w || !h || w * h > 16777216) return null;
      var tmp = document.createElement('canvas');
      tmp.width = w;
      tmp.height = h;
      var ctx = tmp.getContext('2d', { willReadFrequently: true });
      if (!ctx) return null;
      ctx.drawImage(canvas, 0, 0);
      var img = origGetImageData.call(ctx, 0, 0, w, h);
      farblePixels(img.data, w * 3 + h * 5 + 11);
      ctx.putImageData(img, 0, 0);
      return tmp;
    }

    HTMLCanvasElement.prototype.toDataURL = function () {
      try {
        if (this.width > 0 && this.height > 0) {
          var tmp = noisyCopy(this);
          if (tmp) {
            var res = origToDataURL.apply(tmp, arguments);
            tmp.width = tmp.height = 0;
            return res;
          }
        }
      } catch (e) {}
      return origToDataURL.apply(this, arguments);
    };

    HTMLCanvasElement.prototype.toBlob = function (cb) {
      var self = this, args = arguments;
      try {
        if (this.width > 0 && this.height > 0) {
          var tmp = noisyCopy(this);
          if (tmp) {
            return origToBlob.apply(tmp, [function (blob) {
              tmp.width = tmp.height = 0;
              if (typeof cb === 'function') cb.call(self, blob);
            }].concat(Array.prototype.slice.call(args, 1)));
          }
        }
      } catch (e) {}
      return origToBlob.apply(this, args);
    };
  } catch (e) {}

  /* ---------- WebGL parameters ---------- */
  try {
    function patchGL(ctor) {
      if (!ctor || !ctor.prototype) return;
      var orig = ctor.prototype.getParameter;
      if (!orig || orig.__deeptiz) return;
      var patched = function (p) {
        try {
          if (p === 0x9245) return 'Mesa';
          if (p === 0x9246) return 'Mesa Intel(R) UHD Graphics 620 (CML GT2)';
        } catch (e) {}
        return orig.apply(this, arguments);
      };
      patched.__deeptiz = true;
      ctor.prototype.getParameter = patched;
    }
    patchGL(window.WebGLRenderingContext);
    patchGL(window.WebGL2RenderingContext);
  } catch (e) {}

  /* ---------- Audio context farbling ---------- */
  try {
    var origGetChannelData = AudioBuffer.prototype.getChannelData;
    if (origGetChannelData && !origGetChannelData.__deeptiz) {
      var patchedAudio = function (channel) {
        var arr = origGetChannelData.apply(this, arguments);
        try {
          var bytes = new Uint8Array(this.length < 44100 ? this.length : 44100);
          var salt = Math.floor(rand(channel + this.numberOfChannels) * 100000);
          for (var i = 0; i < bytes.length; i++) {
            arr[i] = arr[i] + (rand(salt + i) - 0.5) * 2e-7;
          }
        } catch (e) {}
        return arr;
      };
      patchedAudio.__deeptiz = true;
      AudioBuffer.prototype.getChannelData = patchedAudio;
    }
  } catch (e) {}

  /* ---------- Timezone (UTC) ---------- */
  try {
    Date.prototype.getTimezoneOffset = function () { return 0; };
    var utcMap = {
      getHours: 'getUTCHours', getMinutes: 'getUTCMinutes', getSeconds: 'getUTCSeconds',
      getMilliseconds: 'getUTCMilliseconds', getDate: 'getUTCDate', getDay: 'getUTCDay',
      getMonth: 'getUTCMonth', getFullYear: 'getUTCFullYear'
    };
    for (var localName in utcMap) {
      (function (l, u) {
        try { Date.prototype[l] = Date.prototype[u]; } catch (e) {}
      })(localName, utcMap[localName]);
    }
    if (window.Intl && Intl.DateTimeFormat) {
      var OrigDTF = Intl.DateTimeFormat;
      var DTF = function (locales, options) {
        var opts = {};
        if (options) {
          for (var k in options) {
            if (Object.prototype.hasOwnProperty.call(options, k)) opts[k] = options[k];
          }
        }
        opts.timeZone = 'UTC';
        return new OrigDTF(locales, opts);
      };
      DTF.prototype = OrigDTF.prototype;
      DTF.supportedLocalesOf = OrigDTF.supportedLocalesOf;
      try { Intl.DateTimeFormat = DTF; } catch (e) {}
    }
  } catch (e) {}
})();
