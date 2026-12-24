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
  constructor() { audio = this; this.currentTime = 1; this.sources = []; this.sampleRate = 48000; }
  async resume() { this.state = 'running'; }
  close() { this.state = 'closed'; }
  createBuffer(channels, size, rate) {
    assert.deepEqual([channels, rate], [1, 48000]);
    const samples = new Float32Array(size);
    return {duration: size / rate, getChannelData: () => samples};
  }
  createBiquadFilter() { return {frequency: {}, connect() {}}; }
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

const Hz = 440, played = () => audio.sources.flatMap(s => [...s.buffer.getChannelData(0)]);
let sent = 0;
function send() {
  const raw = new Int16Array(640);
  for (let i = 0; i < 640; i++) raw[i] = 16000 * Math.sin(2 * Math.PI * Hz * sent++ / 16000);
  socket.onmessage({data: raw.buffer});
}

async function run() {
  assert(!socket);
  await button.onclick();

  // Steady delivery: one unbroken tone, with every message joined exactly.
  for (let i = 0; i < 100; i++, audio.currentTime += 0.04) send();
  assert.equal(status.textContent, 'Live');
  assert.equal(audio.sources.length, 100);
  for (let i = 1; i < 100; i++) {
    const a = audio.sources[i - 1], b = audio.sources[i];
    assert(Math.abs(a.time + a.buffer.duration - b.time) < 1e-9);
  }
  const wave = played().slice(480);
  // A pure tone obeys x[n+1] = 2cos(w)x[n] - x[n-1]. A seam would break it.
  const k = 2 * Math.cos(2 * Math.PI * Hz / 48000);
  let worst = 0, peak = 0;
  for (let i = 1; i + 1 < wave.length; i++) {
    worst = Math.max(worst, Math.abs(wave[i + 1] - k * wave[i] + wave[i - 1]));
    peak = Math.max(peak, wave[i]);
  }
  assert(Math.abs(peak - 16000 / 32768) < 0.005);
  assert(worst < 0.0015, 'seam of ' + worst);

  // Bursty Wi-Fi: 200 ms of silence, then five messages together. No gaps.
  const before = audio.sources.length;
  for (let burst = 0; burst < 40; burst++) {
    audio.currentTime += 0.2;
    for (let i = 0; i < 5; i++) send();
  }
  assert.equal(audio.sources.length, before + 200);
  for (let i = before + 1; i < audio.sources.length; i++) {
    const a = audio.sources[i - 1], b = audio.sources[i];
    assert(Math.abs(a.time + a.buffer.duration - b.time) < 1e-9);
  }

  // A long stall leaves a longer cushion afterward, and the backlog is limited.
  audio.currentTime += 3;
  send();
  const cushion = audio.sources.at(-1).time - audio.currentTime;
  assert(cushion > 0.34 && cushion < 0.36);
  const count = audio.sources.length;
  for (let i = 0; i < 100; i++) send();
  assert(audio.sources.length - count < 20);

  // A board clock that runs 0.3% slow must not run the player dry.
  audio.currentTime += 5;
  send();
  const start = audio.sources.length;
  for (let i = 0; i < 3000; i++) { audio.currentTime += 0.04012; send(); }
  assert.equal(audio.sources.length, start + 3000);
  for (let i = start + 1; i < audio.sources.length; i++) {
    const a = audio.sources[i - 1], b = audio.sources[i];
    assert(Math.abs(a.time + a.buffer.duration - b.time) < 1e-9);
  }

  socket.onmessage({data: 'muted'});
  assert(audio.sources.slice(-3).every(s => s.stopped));
  assert.equal(status.textContent, 'Muted on board');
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
  console.log('Player continuity, jitter, drift, mute, reconnect and timeout checks passed.');
}
run().catch(error => { console.error(error); process.exitCode = 1; });
