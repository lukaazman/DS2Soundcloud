const assert = require('assert');
const fs = require('fs');
const vm = require('vm');

const context = { window: {}, setTimeout: fn => fn() };
vm.runInNewContext(fs.readFileSync(__dirname + '/../helper/sc.js', 'utf8'), context);
context.window.SCW.widget = {
  setVolume() {}, pause() {}, skip() {},
  getSounds(cb) { cb([{ title: 'Track', user: { username: 'Artist' }, duration: 123,
                        artwork_url: 'https://i1.sndcdn.com/art.jpg' },
                       { title: 'Other', duration: 456 }]); }
};
context.window.SCW.resolveAll(tracks => {
  assert.strictEqual(tracks[0].artwork, 'https://i1.sndcdn.com/art.jpg');
  assert.strictEqual(tracks[1].artwork, '');
  const messages = [];
  let onMessage;
  const player = {
    document: { getElementById() { return {}; } },
    window: { chrome: { webview: {
      postMessage(value) { messages.push(JSON.parse(value)); },
      addEventListener(_, cb) { onMessage = cb; }
    } } },
    SCW: { widget: { bind() {}, setVolume() {} }, load(_, __, cb) { cb(true); },
           resolveAll(cb) { cb(tracks); } },
    SC: { Widget: { Events: {} } }, setTimeout: fn => fn()
  };
  const html = fs.readFileSync(__dirname + '/../helper/player.html', 'utf8');
  const script = html.match(/<script>\s*\(function[\s\S]*?<\/script>/)[0].slice(8, -9);
  vm.runInNewContext(script, player);
  onMessage({ data: { cmd: 'load', urls: ['https://soundcloud.com/a'] } });
  assert.strictEqual(messages.find(m => m.ev === 'tracks').tracks[0].artwork, tracks[0].artwork);
  console.log('SC ARTWORK METADATA OK');
});
