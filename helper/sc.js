// Shared SoundCloud widget helpers for player.html and setup.html.
// The widget only fills in title/duration for tracks it has visited, and skip() starts playback,
// so resolving keeps the widget muted and pauses any playback it causes.
window.SCW = (function () {
  var OPTS = { auto_play: false, show_artwork: false, show_comments: false, show_user: false,
               show_reposts: false, visual: false };
  var api = { widget: null, resolving: false };

  function query(o) {
    return Object.keys(o).map(function (k) { return k + '=' + encodeURIComponent(o[k]); }).join('&');
  }

  // Load url into the widget (creating it on first use); cb() when loaded, cb(false) after timeoutMs.
  api.load = function (iframe, url, cb, timeoutMs) {
    var done = false, timer = null;
    var finish = function (ok) {
      if (done) return;
      done = true; clearTimeout(timer);
      if (api.debug) api.debug('load ' + (ok ? 'ok' : 'timeout') + ' ' + url);
      cb(ok);
    };
    timer = setTimeout(function () { finish(false); }, timeoutMs || 15000);
    if (!api.widget) {
      iframe.src = 'https://w.soundcloud.com/player/?url=' + encodeURIComponent(url) + '&' + query(OPTS);
      api.widget = SC.Widget(iframe);
      api.widget.bind(SC.Widget.Events.READY, function () { finish(true); });
      api.widget.bind(SC.Widget.Events.PLAY, function () { if (api.resolving) api.widget.pause(); });
    } else {
      var o = {}; for (var k in OPTS) o[k] = OPTS[k];
      o.callback = function () { finish(true); };
      api.widget.load(url, o);
    }
  };

  // The game font has no styled math letters or emoji: NFKC turns "𝑨𝒍𝒐𝒏𝒆" into "Alone",
  // then characters outside the Basic Multilingual Plane (emoji) are dropped.
  api.clean = function (t) {
    t = (t || '').normalize('NFKC').replace(/[\uD800-\uDFFF]/g, '').replace(/\s+/g, ' ').trim();
    return t;
  };

  function toTracks(sounds) {
    return (sounds || []).map(function (s) {
      var title = s.title ? (api.clean(s.title) || s.title) : '';
      return { title: title, user: api.clean((s.user && s.user.username) || ''), duration: s.duration || 0 };
    });
  }

  // Visit every unresolved sound of the loaded playlist, muted; cb(tracks) when done.
  api.resolveAll = function (cb) {
    var w = api.widget;
    api.resolving = true;
    w.setVolume(0);
    var finish = function (sounds) {
      w.pause();
      setTimeout(function () { w.pause(); api.resolving = false; cb(toTracks(sounds)); }, 400);
    };
    var step = function (sounds, i, tries) {
      sounds = sounds || [];
      while (i < sounds.length && sounds[i].title) { i++; tries = 0; }
      if (i >= sounds.length) { w.skip(0); finish(sounds); return; }
      if (tries >= 8) { step(sounds, i + 1, 0); return; } // ~2 s: unavailable track, left empty
      if (tries === 0) w.skip(i);
      setTimeout(function () { w.getSounds(function (s2) { step(s2, i, tries + 1); }); }, 250);
    };
    w.getSounds(function (sounds) { step(sounds, 0, 0); });
  };

  return api;
})();
