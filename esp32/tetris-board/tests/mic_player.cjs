// Exercise the embedded page without needing the board or a sound device.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const html = fs.readFileSync(__dirname + '/../web/mic.html', 'utf8');
const button = { setAttribute() {} }, status = {};
const canvas = { getContext: () => ({clearRect() {}, fillRect() {}}) };
let socket, audio, timer, visibility;
const document = {
  querySelector: name => ({button, '#status': status, canvas})[name],
  addEventListener: (_, fn) => { visibility = fn; }
};
class WebSocket {
  constructor(url) {
    assert.equal(url, 'ws://192.168.4.1/audio');
    socket = this;
  }
  close() { this.closed = true; }
}
class AudioContext {
  constructor() { audio = this; this.currentTime = 1; this.sources = []; }
  async resume() { this.state = 'running'; }
  close() { this.state = 'closed'; }
  createBuffer(channels, size, rate) {
    assert.deepEqual([channels, size, rate], [1, 640, 16000]);
    const samples = new Float32Array(size);
    return {duration: size / rate, getChannelData: () => samples};
  }
  createBufferSource() {
    const source = {
      connect() {},
      start(time) { this.time = time; },
      stop() { this.stopped = true; }
    };
    this.sources.push(source);
    return source;
  }
}
vm.runInNewContext(html.match(/<script>([\s\S]*?)<\/script>/)[1], {
  document, window: {AudioContext}, WebSocket, location: {host: '192.168.4.1'},
  setTimeout(fn) { timer = fn; }, clearTimeout() {}
});

async function run() {
  assert(!socket);
  await button.onclick();
  const raw = new Int16Array(640);
  raw.set([-32768, 0, 16384, 32767]);
  const send = () => socket.onmessage({data: raw.buffer});
  send();
  assert.equal(status.textContent, 'Live');
  assert.deepEqual([...audio.sources[0].buffer.getChannelData(0).slice(0, 4)],
    [-1, 0, 0.5, 32767 / 32768]);
  for (let i = 0; i < 100; i++) send();
  assert.equal(audio.sources.length, 4);
  assert(Math.abs(audio.sources[1].time - audio.sources[0].time - 0.04) < 1e-6);
  socket.onmessage({data: 'muted'});
  assert(audio.sources.every(s => s.stopped));
  assert.equal(status.textContent, 'Muted on board');
  audio.currentTime = 7;
  send();
  assert.equal(audio.sources.at(-1).time, 7.1);
  const stale = socket;
  await button.onclick();
  assert(socket.closed && audio.state === 'closed');
  await button.onclick();
  stale.onclose();
  assert(!socket.closed);
  timer();
  assert(socket.closed && audio.state === 'closed');
  await button.onclick();
  document.hidden = true;
  visibility();
  assert(socket.closed && audio.state === 'closed');
  console.log('Player PCM, buffering, mute, stop, reconnect and timeout checks passed.');
}
run().catch(error => { console.error(error); process.exitCode = 1; });
