// node tests/ble_controller_ui_test.mjs
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { createContext, runInContext } from "node:vm";

// Run the controller's own script with a small DOM and a fake Web Bluetooth device.
const html = readFileSync(new URL("../tools/yadokari_deck/index.html", import.meta.url), "utf8");

function element(dataset = {}) {
  return {
    dataset, children: [], childNodes: [], events: {}, textContent: "", value: "", disabled: false,
    parentElement: { setAttribute() {}, style: { setProperty(key, value) { this[key] = value; } } },
    showModal() { this.open = true; }, close() { this.open = false; this.events.close(); },
    style: { setProperty(key, value) { this[key] = value; } }, classList: { toggle() {}, remove() {} },
    addEventListener(event, fn) { this.events[event] = fn; },
    removeEventListener(event, fn) { if (this.events[event] === fn) delete this.events[event]; },
    append(child) { this.children.push(child); },
    setAttribute() {},
    click() { if (!this.disabled) return this.events.click(); }
  };
}
const ids = {};
for (const [tag, id] of html.matchAll(/<[^>]*\bid="(\w+)"[^>]*>/g)) {
  ids[id] = { ...element(), disabled: /\bdisabled\b/.test(tag) };
}
const { connectBtn, micBtn, ledControls, ledStatus, volumeSlider, volumeValue } = ids;
const actions = [...html.matchAll(/<button [^>]*data-cmd="([^"]+)"[^>]*>/g)].map(([tag, cmd]) => {
  if (tag.includes('id="stopBtn"')) return ids.stopBtn;
  return element({ cmd, expression: tag.match(/data-expression="([^"]+)"/)?.[1] });
});
ids.stopBtn.dataset.cmd = "N";
const faces = [...html.matchAll(/data-face="([^"]+)"/g)].map(([, face]) => element({ face }));
const dance = actions.find(btn => btn.dataset.cmd === "D"), face = faces.find(btn => btn.dataset.face === "happy");
const tabs = ["drive", "faces", "motion", "lights"].map(tab => element({ tab }));
const preset = element({ preset: "CANDLE" });
preset.textContent = "キャンドルライト";
const presets = [...html.matchAll(/data-preset="([^"]+)"/g)].map(([, mode]) =>
  mode === "CANDLE" ? preset : element({ preset: mode }));
ledControls.querySelectorAll = () => presets;
const document = {
  ...element(), getElementById: id => ids[id], createElement: () => element(),
  documentElement: {},
  querySelectorAll: sel => ({
    ".btn-action": actions, ".btn-face": faces, ".btn-action, .btn-face": [...actions, ...faces],
    "#tabs button": tabs
  })[sel] || []
};
const timers = new Set();
function expireTimers() {
  for (const fn of [...timers]) if (timers.delete(fn)) fn();
}
const view = bytes => new DataView(Uint8Array.from(bytes).buffer);
function characteristic(bytes) {
  return {
    ...element(), value: view(bytes),
    async readValue() { return this.value; },
    async startNotifications() {},
    notify(next) {
      this.value = view(next);
      this.events.characteristicvaluechanged?.({ target: this });
    }
  };
}
const writes = [];
let nextWrite;
const rx = {
  async writeValueWithoutResponse(data) {
    writes.push(new TextDecoder().decode(data));
    const result = nextWrite;
    nextWrite = undefined;
    await result;
  }
};
function blockWrite() {
  let resolve, reject;
  nextWrite = new Promise((ok, fail) => { resolve = ok; reject = fail; });
  return { resolve, reject };
}
const mic = characteristic([0]);
const chars = { 2: rx, 3: characteristic(new TextEncoder().encode("PIX OFF")), 4: characteristic([50]), 5: mic };
const device = element();
device.id = "robot-a";
device.gatt = {
  connected: false,
  async connect() { this.connected = true; return this; },
  async getPrimaryService() { return this; },
  async getCharacteristic(id) {
    const c = chars[id[7]];
    if (!c) throw new Error("Unavailable");
    return c;
  },
  disconnect() { this.connected = false; device.events.gattserverdisconnected(); }
};
let driveTick, networkTick;
function clearInterval(id) {
  if (id === driveTick) driveTick = undefined;
  if (id === networkTick) networkTick = undefined;
}
const ctx = createContext({
  window: element(), document, navigator: { bluetooth: { requestDevice: async () => device } },
  setTimeout(fn) { timers.add(fn); return fn; }, clearTimeout: fn => timers.delete(fn),
  setInterval(fn, ms) {
    if (ms === 3000) networkTick = fn;
    else driveTick = fn;
    return fn;
  }, clearInterval,
  TextEncoder, TextDecoder, URL
});
runInContext(html.match(/<script>([\s\S]*?)<\/script>/)[1], ctx);
// A fresh browser opens in English. Exercise the Japanese UI below.
assert.equal(document.documentElement.lang, "en");
assert.equal(ids.language.value, "en");
assert.equal(ids.connectLabel.textContent, "Connect");
assert.equal(ids.statusText.textContent, "BLE offline");
ids.language.value = "ja";
ids.language.events.change();
assert.equal(ids.connectLabel.textContent, "BLE 接続");
const idle = () => runInContext("writeDone", ctx);
function checkMic(text, disabled) {
  assert.match(micBtn.textContent, text);
  assert.equal(micBtn.disabled, disabled);
}

assert(micBtn.disabled && ledControls.disabled && volumeSlider.disabled && dance.disabled && face.disabled);
micBtn.click();
await connectBtn.click();
assert.deepEqual(writes, []);
checkMic(/OFF/, false);
micBtn.click();
micBtn.click();
await idle();
assert.deepEqual(writes, ["MIC 1"]);
checkMic(/切り替え中/, true);
mic.notify([1]);
checkMic(/ON/, false);
mic.notify([0]);
checkMic(/OFF/, false);

// Failed or unconfirmed writes never imply a mute state. A retry always requests mute.
for (const failure of [true, false]) {
  if (failure) nextWrite = Promise.reject(new Error("Write failed"));
  micBtn.click();
  await idle();
  if (!failure) expireTimers();
  checkMic(failure ? /送信失敗/ : /状態未確認/, false);
  micBtn.click();
  await idle();
  assert.equal(writes.at(-1), "MIC 0");
  mic.notify([1]); // Late confirmation from the first request.
  checkMic(/切り替え中/, true);
  mic.notify([0]);
  checkMic(/OFF/, false);
}

// A timeout behind a stalled write cancels the queued unmute.
const blocker = blockWrite();
dance.click();
micBtn.click();
expireTimers();
micBtn.click();
blocker.resolve();
await idle();
assert.deepEqual(writes.slice(-2), ["D", "MIC 0"]);
mic.notify([0]);

// A delayed mute is still useful even if its confirmation timed out.
mic.notify([1]);
const slowAction = blockWrite();
dance.click();
micBtn.click();
expireTimers();
slowAction.resolve();
await idle();
assert.deepEqual(writes.slice(-2), ["D", "MIC 0"]);
mic.notify([0]);

// A late failure from a timed-out request must not cancel a newer retry.
const old = blockWrite();
micBtn.click();
expireTimers();
micBtn.click();
old.reject(new Error("Late failure"));
await idle();
assert.equal(writes.at(-1), "MIC 0");
checkMic(/切り替え中/, true);
mic.notify([0]);

// Disconnecting cancels a queued unmute before flushing the other writes.
const slowFace = blockWrite();
face.click();
micBtn.click();
const leaving = connectBtn.click();
slowFace.resolve();
await leaving;
assert.equal(writes.at(-1), "FACE happy");
await connectBtn.click();
checkMic(/OFF/, false);

// Even a stuck write cannot trap the disconnect button or block the next session.
const interrupted = blockWrite();
micBtn.click();
const disconnect = connectBtn.click();
expireTimers();
await disconnect;
mic.notify([1]);
checkMic(/未接続/, true);
assert(ledControls.disabled && dance.disabled && volumeSlider.disabled && !connectBtn.disabled);
assert.equal(ids.volumeMeter.style["--level"], "0%");
await connectBtn.click();
assert.equal(ids.volumeMeter.style["--level"], "50%");
checkMic(/ON/, false);
micBtn.click();
assert.equal(writes.at(-1), "MIC 0");
interrupted.reject(new Error("Old connection"));
await idle();
checkMic(/切り替え中/, true);
mic.notify([0]);
mic.notify([]);
checkMic(/未登録/, true);
mic.notify([2]);
checkMic(/取得失敗/, true);
device.gatt.disconnect();
assert(!timers.size);

// A missing RX aborts the connection. Missing mic support only disables that control.
delete chars[2];
await connectBtn.click();
assert(!device.gatt.connected && !connectBtn.disabled);
chars[2] = rx;
delete chars[5];
await connectBtn.click();
checkMic(/取得失敗/, true);
face.click();
await idle();
assert.equal(writes.at(-1), "FACE happy");
nextWrite = Promise.reject(new Error("LED write failed"));
preset.click();
await idle();
assert.match(ledStatus.textContent, /送信失敗/);
preset.click();
await idle();
assert.equal(ledStatus.textContent, preset.textContent);
ids.language.value = "en";
ids.language.events.change();
assert.equal(ledStatus.textContent, "Candle");
ids.language.value = "ja";
ids.language.events.change();
assert.equal(ledStatus.textContent, preset.textContent);
volumeSlider.valueAsNumber = 26;
volumeSlider.events.input();
assert.equal(ids.volumeMeter.style["--level"], "26%");
volumeSlider.events.change();
await idle();
assert.equal(volumeValue.textContent, "26%");
assert.equal(writes.at(-1), "VOL 26");

// Keep slight steering near the rim and stop inside the central dead zone.
const stick = ids.stickZone;
stick.clientWidth = 200;
stick.getBoundingClientRect = () => ({ left: 0, top: 0, width: 200, height: 200 });
stick.setPointerCapture = () => {};
stick.hasPointerCapture = () => false;
const pointer = (clientX, clientY) => ({ pointerId: 1, button: 0, clientX, clientY });
stick.events.pointerdown(pointer(104, 32));
await idle();
assert.equal(ids.vxVal.parentElement.style["--level"], "100%");
stick.events.pointermove(pointer(168, 104));
driveTick();
await idle();
assert.equal(ids.omVal.parentElement.style["--level"], "100%");
stick.events.pointermove(pointer(102, 102));
driveTick();
await idle();
assert.deepEqual(writes.slice(-3), ["M 1.00 0.06", "M -0.06 1.00", "N"]);
stick.events.pointerup(pointer(102, 102));
await idle();
assert.equal(ids.vxVal.parentElement.style["--level"], "0%");
assert.equal(ids.omVal.parentElement.style["--level"], "0%");
assert.equal(driveTick, undefined);

const { wifiSsid, wifiPass, wifiSend, wifiStatus, wifiLink, wsUrl, wsSend, wsStatus, wsLink } = ids;
const inputs = () => [wifiSsid.value, wifiPass.value, wsUrl.value];
const draft = ["私の iPhone", "test|password", "wss://robot.invalid/robot/ws?token=private"];
const wifiFrame = `WIFI ${draft[0]}|${draft[1]}`;
const wsFrame = "WS wss://robot.invalid|443|/robot/ws?token=private";
function checkLinks(wifi, ws) {
  assert.match(wifiLink.textContent, wifi);
  assert.match(wsLink.textContent, ws);
}

// Older firmware can accept settings but cannot confirm either connection.
checkLinks(/取得不可/, /取得不可/);
wsUrl.value = "ws://robot.invalid:8000";
wsSend.click();
await idle();
assert.equal(writes.at(-1), "WS ws://robot.invalid|8000|/ws");
[wifiSsid.value, wifiPass.value, wsUrl.value] = draft;
wifiSend.click();
await idle();
wsSend.click();
await idle();
assert.deepEqual(writes.slice(-2), [wifiFrame, wsFrame]);
assert.deepEqual(inputs(), draft);
assert.doesNotMatch(wifiStatus.textContent + wsStatus.textContent, /保存しました/);
device.gatt.disconnect();
checkLinks(/未確認/, /未確認/);
assert.deepEqual(inputs(), draft);

// Read the initial snapshot, then follow actual link changes independently of writes.
const network = characteristic([1, 0, 0, 255, 1, 7, 1]);
chars[6] = network;

// A read-only network monitor polls every 3 s. A GATT client may accept only
// one operation at a time. Never lose the stop on release to a concurrent read.
network.startNotifications = async () => { throw new Error("Read only"); };
await connectBtn.click();
const readNormally = network.readValue;
let endRead;
network.readValue = () => new Promise(resolve => { endRead = () => resolve(network.value); });
stick.events.pointerdown(pointer(100, 32));
await idle();
networkTick();
assert.equal(endRead, undefined, "polling should yield to active driving");
stick.events.pointerup(pointer(100, 32));
await idle();
assert.deepEqual(writes.slice(-2), ["M 1.00 0.00", "N"]);

// A read started just before the press must keep the latest command queued.
// Releasing during the read cancels the unsent motion, but still sends N.
const read = networkTick();
const beforeDrive = writes.length;
stick.events.pointerdown(pointer(100, 32));
stick.events.pointerup(pointer(100, 32));
assert.equal(writes.length, beforeDrive);
endRead();
await read;
await idle();
assert.deepEqual(writes.slice(beforeDrive), ["N"]);

// A late read from the previous link must not flush its stop on the next link.
const staleRead = networkTick();
stick.events.pointerdown(pointer(100, 32));
stick.events.pointerup(pointer(100, 32));
device.gatt.disconnect();
assert.equal(networkTick, undefined);
network.readValue = readNormally;
network.startNotifications = async () => {};
await connectBtn.click();
endRead();
await staleRead;
assert.equal(writes.length, beforeDrive + 1);

// Only stops get retried, on the same link, ahead of subsequent writes.
const stops = [];
rx.writeValueWithResponse = async data => {
  stops.push(new TextDecoder().decode(data));
  if (stops.length !== 2) throw new Error("GATT busy");
};
const release = () => {
  stick.events.pointerdown(pointer(100, 32));
  stick.events.pointerup(pointer(100, 32));
};
release();
face.click();
await new Promise(setImmediate);
assert.deepEqual(stops, ["N"]);
assert.equal(writes.at(-1), "M 1.00 0.00");
expireTimers();
await idle();
assert.deepEqual(stops, ["N", "N"]);
assert.equal(writes.at(-1), "FACE happy");
release();
await new Promise(setImmediate);
device.gatt.disconnect();
await connectBtn.click();
expireTimers();
await new Promise(setImmediate);
assert.equal(stops.length, 3, "do not retry across connections");
release();
for (let i = 0; i < 3; ++i) {
  await new Promise(setImmediate);
  expireTimers();
}
await idle();
assert.equal(stops.length, 6, "bounded retries even on permanent failure");
assert.match(ids.log.textContent, /停止命令の送信に失敗/);
delete rx.writeValueWithResponse;
assert.deepEqual(inputs(), draft);
checkLinks(/未設定/, /未設定/);
network.notify([1, 3, 1, 255, 1, 7, 1]);
checkLinks(/SSID未検出/, /Wi-Fi待ち/);
for (const invalid of [[1, 2, 3], [2, 2, 3, 255, 1, 7, 1], [1, 2, 9, 255, 1, 7, 1]]) {
  network.notify(invalid);
  checkLinks(/取得不可/, /取得不可/);
}

// Catch up on notifications missed while the phone was showing hotspot settings.
document.hidden = true;
document.events.visibilitychange();
network.value = view([1, 4, 1, 255, 1, 7, 1]);
document.hidden = false;
document.events.visibilitychange();
await new Promise(setImmediate);
checkLinks(/接続失敗/, /Wi-Fi待ち/);
assert.deepEqual(inputs(), draft);

// A previous save result must not acknowledge a new write. Sequence numbers wrap.
wifiSend.click();
await idle();
assert.equal(writes.at(-1), wifiFrame);
network.notify([1, 5, 1, 255, 1, 7, 1]);
checkLinks(/切断/, /Wi-Fi待ち/);
assert.doesNotMatch(wifiStatus.textContent, /保存しました/);
network.notify([1, 5, 1, 0, 2, 7, 1]);
assert.match(wifiStatus.textContent, /保存に失敗/);
assert.deepEqual(inputs(), draft);
const wifiWrite = blockWrite();
wifiSend.click();
network.notify([1, 1, 1, 1, 1, 7, 1]); // Notification arrives before the BLE write promise settles.
wifiWrite.resolve();
await idle();
assert.match(wifiStatus.textContent, /保存しました/);
checkLinks(/接続中/, /Wi-Fi待ち/);
network.notify([1, 2, 2, 1, 1, 7, 1]);
checkLinks(/接続済み/, /接続中/);

// A missing confirmation allows retry. Only the WebSocket sequence can confirm it.
wsSend.click();
await idle();
network.notify([1, 2, 4, 2, 1, 7, 1]);
checkLinks(/接続済み/, /再接続中/);
expireTimers();
await new Promise(setImmediate);
assert(!wsSend.disabled);
assert.doesNotMatch(wsStatus.textContent, /保存しました/);
wsSend.click();
await idle();
assert.deepEqual(writes.slice(-2), [wsFrame, wsFrame]);
network.notify([1, 2, 4, 2, 1, 8, 2]);
assert.match(wsStatus.textContent, /保存に失敗/);
wsSend.click();
await idle();
network.notify([1, 2, 3, 2, 1, 9, 1]);
assert.match(wsStatus.textContent, /保存しました/);
checkLinks(/接続済み/, /接続済み/);
assert.deepEqual(inputs(), draft);

// Browser errors may include the entire payload. Never echo it to a status or log.
for (const [send, frame, status] of [[wifiSend, wifiFrame, wifiStatus], [wsSend, wsFrame, wsStatus]]) {
  assert(!send.disabled);
  nextWrite = Promise.reject(new Error(`Failed to write ${frame}`));
  send.click();
  await idle();
  assert.match(status.textContent, /送信.*失敗/);
  assert.deepEqual(inputs(), draft);
  assert.doesNotMatch(ids.log.textContent + wifiStatus.textContent + wsStatus.textContent,
                      /test\|password|token=private/);
}
device.gatt.disconnect();
network.notify([1, 2, 3, 2, 1, 9, 1]);
checkLinks(/未確認/, /未確認/);
assert(!timers.size);
device.id = "robot-b";
await connectBtn.click();
assert.deepEqual(inputs(), ["", "", ""]);

// Trim uses TX notifications only. TX reads and PIX notifications still control LEDs.
const { trimPanel, trimLegs, trimState, trimStatus, trimSave, trimUndo, trimReset, trimRefresh, trimStop } = ids;
const tx = chars[3];
const reply = text => {
  const stored = tx.value;
  tx.notify(new TextEncoder().encode(text));
  if (/^U?TRIM /.test(text)) tx.value = stored; // Transient notification, never the read value.
};
const legs = [0, 1, 2, 3].map(i => {
  const [label, close, angle, open] = trimLegs.children.slice(4 * i);
  assert.equal(label.children[0].textContent, "CH" + i);
  return { close, angle, open };
});
const angles = () => legs.map(({ angle }) => angle.textContent);
assert(!writes.some(cmd => cmd.startsWith("TRIM ")));
trimPanel.open = true;
trimPanel.events.toggle();
await idle();
assert.equal(writes.at(-1), "TRIM GET");
reply("PIX CANDLE");
assert.equal(ledStatus.textContent, preset.textContent);
for (const text of ["TRIM X+00+00+00+00", "TRIM D+00-16+00+00", "TRIM S+00+00+00"]) reply(text);
assert(legs[0].open.disabled && trimSave.disabled && trimRefresh.disabled);
expireTimers();
assert.match(trimStatus.textContent, /応答がありません/);
trimRefresh.click();
await idle();
reply("TRIM S+00-02-15+15");
assert.deepEqual(angles(), ["0°", "-2°", "-15°", "+15°"]);
assert(legs[2].close.disabled && legs[3].open.disabled && trimSave.disabled && trimUndo.disabled);
assert.equal(ledStatus.textContent, preset.textContent);

// Each click waits for the bot's absolute angle, even when a notification precedes write completion.
legs[0].close.click();
legs[1].open.click();
await idle();
assert.equal(writes.at(-1), "TRIM FL -1");
assert.equal(angles()[0], "0°");
reply("TRIM B+00-02-15+15");
assert.match(trimStatus.textContent, /停止・中立/);
trimStop.click();
await idle();
assert.equal(writes.at(-1), "N");
legs[1].open.click();
await idle();
assert.equal(writes.at(-1), "TRIM FR -1");
reply("TRIM D+00-01-15+15");
assert.match(trimState.textContent, /未保存/);
trimSave.click();
await idle();
assert.equal(writes.at(-1), "TRIM SAVE");
assert.match(trimState.textContent, /確認中/);
reply("TRIM E+00-01-15+15");
assert.match(trimStatus.textContent, /保存に失敗/);
const saving = blockWrite();
trimSave.click();
reply("TRIM S+00-01-15+15");
saving.resolve();
await idle();
assert.match(trimState.textContent, /保存済み/);
trimReset.click();
await idle();
assert.equal(writes.at(-1), "TRIM RESET");
reply("TRIM D+00+00+00+00");
assert(trimReset.disabled && !trimUndo.disabled);
trimUndo.click();
await idle();
assert.equal(writes.at(-1), "TRIM UNDO");
reply("TRIM S+00-01-15+15");
reply("UTRIM D+00-01-14+15"); // An adjustment from USB.
assert.equal(angles()[2], "-14°");
assert.match(trimState.textContent, /未保存/);
assert.equal(ledStatus.textContent, preset.textContent);
reply("UTRIM S+00-01-16+15");
assert.equal(angles()[2], "-14°");
legs[3].close.click();
await idle();
assert.equal(writes.at(-1), "TRIM RR 14");
reply("TRIM I+00-01-14+15");
assert(trimSave.disabled && !trimRefresh.disabled);
trimRefresh.click();
await idle();
reply("TRIM D+00-01-14+15");

// A USB notification cannot acknowledge a BLE save, even while it is still queued.
const busy = blockWrite();
const beforeSave = writes.length;
face.click();
trimSave.click();
reply("UTRIM D+00-01-14+15");
reply("TRIM S+00-01-14+15"); // A late report from older firmware, before the write starts.
assert.match(trimState.textContent, /確認中/);
assert(trimSave.disabled && trimRefresh.disabled);
busy.resolve();
await idle();
assert.deepEqual(writes.slice(beforeSave), ["FACE happy", "TRIM SAVE"]);
reply("UTRIM S+00-01-14+15");
assert.match(trimState.textContent, /確認中/);
reply("TRIM E+00-01-14+15");
assert.match(trimStatus.textContent, /保存に失敗/);

// Timed-out saves must not reach the bot later. Forget all values on disconnect.
const stalled = blockWrite();
face.click();
trimSave.click();
reply("UTRIM S+00-01-14+15");
expireTimers();
stalled.resolve();
await idle();
assert.equal(writes.at(-1), "FACE happy");
assert(trimSave.disabled && legs[1].open.disabled);
nextWrite = Promise.reject(new Error("Failed"));
trimRefresh.click();
await idle();
assert.match(trimStatus.textContent, /送信に失敗/);
trimRefresh.click();
await idle();
device.gatt.disconnect();
reply("TRIM D+00-01-14+15");
reply("UTRIM D+00-01-14+15");
assert(!timers.size && trimRefresh.disabled && trimSave.disabled);
assert.deepEqual(angles(), Array(4).fill("—"));
reply("PIX OFF");
const beforeReconnect = writes.length;
await connectBtn.click();
await idle();
assert.deepEqual(writes.slice(beforeReconnect), ["TRIM GET"]);
reply("TRIM U+00+00+00+00");
assert.match(trimStatus.textContent, /ドライバー/);
assert(legs[0].open.disabled && !trimRefresh.disabled);
device.gatt.disconnect();
tx.startNotifications = async () => { throw new Error("Read only"); };
await connectBtn.click();
assert(trimRefresh.disabled && !ledControls.disabled && writes.length === beforeReconnect + 1);
device.gatt.disconnect();
tx.startNotifications = async () => {};
reply("Unknown UART");
delete chars[4];
delete chars[6];
await connectBtn.click();
assert(trimRefresh.disabled && writes.length === beforeReconnect + 1);

// Every action from the Stick menu has an equivalent web command.
const menu = readFileSync(new URL("../tools/yadokari_stick/src/Menu.cpp", import.meta.url), "utf8");
const menuCommands = [...menu.matchAll(/\{Text::\w+, "([^"]+)"/g)].map(match => match[1]);
const press = (key, type = "keydown") => ctx.window.events[type]({ key, preventDefault() {} });
const { pttBtn, pttLabel, micState, app, openSettings, closeSettings, language } = ids;
const touch = { pointerId: 4, button: 0, preventDefault() {} };
pttBtn.setPointerCapture = () => {};
function hold() {
  pttBtn.events.pointerdown(touch);
  assert.equal(pttLabel.textContent, "応答待ち");
}
device.gatt.disconnect();
chars[4] = characteristic([50]);
chars[5] = mic;
mic.value = view([0]);
trimPanel.open = false;
reply("PIX OFF");
await connectBtn.click();
const catalogStart = writes.length;
for (const btn of [...actions, ...faces]) btn.click();
for (const btn of presets) { btn.click(); await idle(); }
for (const color of ids.ledPalette.children) {
  color.click();
  ids.ledFill.click();
  await idle();
}
ids.ledOff.click();
await idle();
for (const cmd of menuCommands) assert(writes.slice(catalogStart).includes(cmd), cmd);
assert.equal(menuCommands.length, 31);

// Rows group gestures, postures and tilts. Combined pads write the pose before the face.
const pads = actions.filter(btn => btn !== ids.stopBtn);
assert.deepEqual(pads.map(btn => btn.dataset.cmd), [
  "D", "W", "POSE wave_hand", "W",
  "C", "POSE prone", "POSE prone", "N",
  "POSE tilt_left", "POSE tilt_forward", "POSE tilt_backward", "POSE tilt_right"
]);
for (const [pose, expression] of [["W", "struggling"], ["POSE prone", "sleepy"], ["N", "surprised"]]) {
  const before = writes.length;
  pads.find(btn => btn.dataset.expression === expression).click();
  await idle();
  assert.deepEqual(writes.slice(before), [pose, "FACE " + expression]);
}

// The B shortcut is momentary and cannot toggle a continuously active mic.
const start = writes.length;
press("b");
press("b", "keyup");
await idle();
assert.deepEqual(writes.slice(start), ["PTT 1", "PTT 0"]);
mic.notify([0]);
mic.notify([1]);
assert(pttBtn.disabled);
pttBtn.events.pointerdown(touch);
press("b");
expireTimers();
mic.notify([0]);
assert.equal(writes.length, start + 2);
press("w");
await idle();
press("b");
await idle();
assert.equal(driveTick, undefined);
assert.deepEqual(writes.slice(-3), ["M 1.00 0.00", "N", "PTT 1"]);
assert.match(pttLabel.textContent, /応答待ち/);
mic.notify([1]);
assert.match(pttLabel.textContent, /話せます/);
assert.match(micState.textContent, /離すと送信/);
assert(micBtn.disabled);
press("w");
press("b", "keyup");
await idle();
assert.equal(writes.at(-1), "PTT 0");
mic.notify([0]);
assert(!pttBtn.disabled);
checkMic(/OFF/, false);

// Each exit must submit exactly once, even if release events overlap.
for (const release of [
  () => pttBtn.events.pointerup(touch),
  () => pttBtn.events.pointercancel(touch),
  () => pttBtn.events.lostpointercapture(touch),
  () => ctx.window.events.blur(),
  () => tabs[2].click(),
  () => { document.hidden = true; document.events.visibilitychange(); document.hidden = false; },
  () => { openSettings.click(); closeSettings.click(); },
  () => expireTimers(), // maximum hold
]) {
  const first = writes.length;
  hold();
  await idle();
  mic.notify([1]);
  release();
  pttBtn.events.lostpointercapture(touch);
  await idle();
  mic.notify([0]);
  assert.deepEqual(writes.slice(first), ["PTT 1", "PTT 0"]);
}

// A busy GATT operation cannot be interrupted. Release must go next, and
// neither queueing nor completing the write confirms that recording stopped.
function checkEnding() {
  assert.equal(pttLabel.textContent, "終了中");
  assert.equal(micBtn.textContent, "終了確認中");
  assert.equal(micState.textContent, "終了確認中");
  assert(pttBtn.disabled && micBtn.disabled);
}
hold();
await idle();
mic.notify([1]);
const congested = blockWrite();
const releaseStart = writes.length;
face.click();
dance.click();
ids.ledOff.click();
pttBtn.events.pointerup(touch);
checkEnding();
expireTimers();
assert.deepEqual(writes.slice(releaseStart), ["FACE happy"]);
checkEnding();
mic.notify([0]); // A stale mute before the stop is sent cannot confirm it.
checkEnding();
mic.notify([1]);
const endingWrite = blockWrite();
congested.resolve();
await new Promise(setImmediate);
assert.deepEqual(writes.slice(releaseStart), ["FACE happy", "PTT 0"]);
checkEnding();
endingWrite.resolve();
await idle();
assert.deepEqual(writes.slice(releaseStart), ["FACE happy", "PTT 0", "D", "PIX OFF"]);
checkEnding();
mic.notify([1]);
checkEnding();
mic.notify([0]);
checkMic(/OFF/, false);
assert.equal(micState.textContent, "ミュート");
assert(!pttBtn.disabled);

// Releasing before the queued start reaches BLE must never start recording.
const delay = blockWrite();
dance.click();
hold();
pttBtn.events.pointerup(touch);
delay.resolve();
await idle();
assert.equal(writes.at(-1), "D");
assert(!pttBtn.disabled);

// If the notification is missed, the characteristic is read back.
hold();
await idle();
mic.value = view([1]);
expireTimers();
await idle();
assert.match(pttLabel.textContent, /話せます/);
pttBtn.events.pointercancel(touch);
await idle();
checkEnding();
mic.value = view([0]);
expireTimers();
await idle();
assert(!pttBtn.disabled);
checkMic(/OFF/, false);
assert.equal(micState.textContent, "ミュート");

// An active readback after release is not a mute confirmation.
hold();
await idle();
mic.notify([1]);
pttBtn.events.pointerup(touch);
await idle();
checkEnding();
expireTimers();
await idle();
checkMic(/状態未確認/, false);
assert.notEqual(micState.textContent, "ミュート");
assert(pttBtn.disabled);
micBtn.click();
await idle();
assert.equal(writes.at(-1), "MIC 0");
mic.notify([0]);
expireTimers();

hold();
await idle();
mic.notify([1]);
device.gatt.disconnect();
const previous = writes.length;
expireTimers();
await connectBtn.click();
pttBtn.events.pointerup(touch);
assert.equal(writes.length, previous);
mic.notify([0]);

// Settings suppress all drive and voice shortcuts. Tabs stop an active drive.
tabs[0].click();
press("a");
await idle();
tabs[3].click();
await idle();
assert.equal(app.dataset.tab, "lights");
assert.deepEqual(writes.slice(-2), ["M 0.00 -1.00", "N"]);
openSettings.click();
press("w");
press("b");
expireTimers();
assert.equal(driveTick, undefined);
assert.equal(writes.at(-1), "N");
language.value = "en";
language.events.change();
assert.equal(pttLabel.textContent, "Hold to talk");
assert.equal(ids.statusText.textContent, "BLE online");
language.value = "ja";
language.events.change();
closeSettings.click();
ids.flipX.checked = true;
press("d");
await idle();
press("Escape");
await idle();
assert.deepEqual(writes.slice(-2), ["M 0.00 -1.00", "N"]);

// End writes are retried on the same link. A disconnect must never
// replay a PTT start in a later session.
hold();
await idle();
mic.notify([1]);
nextWrite = Promise.reject(new Error("busy"));
pttBtn.events.pointerup(touch);
await new Promise(setImmediate);
expireTimers();
await idle();
assert.deepEqual(writes.slice(-2), ["PTT 0", "PTT 0"]);
mic.notify([0]);
pttBtn.events.pointerdown(touch);
const beforeDrop = writes.length;
device.gatt.disconnect();
expireTimers();
await connectBtn.click();
assert.equal(writes.length, beforeDrop);

// Volume feedback follows the robot even if a write succeeded but was ignored.
volumeSlider.valueAsNumber = 84;
volumeSlider.events.input();
volumeSlider.events.change();
await idle();
for (let i = 0; i < 6; i++) {
  expireTimers();
  await idle();
}
assert.equal(volumeValue.textContent, "50%");
assert.equal(ids.volumeMeter.style["--level"], "50%");
assert.equal(writes.filter(cmd => cmd === "VOL 84").length, 1);

console.log("BLE controller UI passed");
