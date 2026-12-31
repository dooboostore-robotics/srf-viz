// The E-STOP in the target menu, pressed with a real mouse and real keys: what goes out for one App, for all, held, and while the menu is drawn again under the finger. Runs in a real Chrome: node test_e_stop.mjs <srf_viz_web> [www]
import assert from 'node:assert/strict';
import { hasChrome, open, sleep } from './browser.mjs';
import { gateway } from './gateway.mjs';

if (!hasChrome()) { console.log('skipped: no Chrome'); process.exit(77); }
const server = await gateway(process.argv[2], { www: process.argv[3] ?? new URL('../../artifacts/web', import.meta.url).pathname });
// the gateway of this test: keeps the state of three robots and of an App without an E-STOP, and what it was asked
const page = await open(server.url + '?lang=en&debug', { before: `
  globalThis.asked = []; globalThis.polls = 0; globalThis.answers = true;
  const robot = (id, more) => ({ id, label: id, text: 'text of ' + id, tooltip: 'stop ' + id, pause_tooltip: 'pause ' + id, press: '', level: '', on: false, alarm: false, unknown: false, resettable: false, reachable: true, none: false, ...more });
  globalThis.robots = [robot('22bb'), robot('44dd'), robot('55ee', { reachable: false }), robot('66ff', { none: true }), robot('11aa')];
  let count = 0;
  globalThis.press = (id, level) => { for (const one of robots) if (!id || one.id === id) Object.assign(one, { level, on: true, resettable: true, press: 'press ' + ++count }); };
  globalThis.WebSocket = class {
    static CONNECTING = 0; static OPEN = 1; static CLOSED = 3;
    readyState = 0; bufferedAmount = 0;
    constructor() { globalThis.socket = this; setTimeout(() => { if (globalThis.refuse) this.close(); else { this.readyState = 1; this.onopen?.({}); } }, 10); }
    close() { this.readyState = 3; this.onclose?.({}); }
    send(data) {
      if (typeof data !== 'string') return;
      const { id, method, params, app } = JSON.parse(data);
      if (!method) return;
      if (method === 'e_stop/state') ++polls; else if (method.startsWith('e_stop/')) asked.push([method, params, app ?? 'the gateway']);
      if (!answers) return;
      if (method === 'e_stop/press') press(params.id, params.level);
      if (method === 'e_stop/reset') for (const one of robots) if (one.id === params.id && one.press === params.press) Object.assign(one, { level: '', on: false, resettable: false });
      const result = method.startsWith('e_stop/') ? { tooltip: 'stop all', pause_tooltip: 'pause all', robots } : method === 'viz/self' ? { name: 'zzz_viz', id: 'ff00' } : {};
      const reply = JSON.stringify({ id, ok: true, result });
      setTimeout(() => this.onmessage?.({ data: reply }), 1);
    }
  };` });
const { evaluate, send } = page;
const [ANT, BEE, CAT, FOX, OWL] = ['ant#11aa', 'bee#22bb', 'cat#44dd', 'fox#55ee', 'owl#66ff'];
const until = async (what, code) => { for (let i = 0; i < 80; ++i) { if (await evaluate(code)) return; await sleep(50); } assert.fail('waited for ' + what); };
const mouse = (type, x, y) => send('Input.dispatchMouseEvent', { type, x, y, button: 'left', buttons: type === 'mouseReleased' ? 0 : 1, clickCount: 1 });
const middle = (selector) => evaluate(`(() => { const { left, top, width, height } = document.querySelector(${JSON.stringify(selector)}).getBoundingClientRect(); return [left + width / 2, top + height / 2]; })()`);
const click = async (selector) => { const at = await middle(selector); await mouse('mousePressed', ...at); await mouse('mouseReleased', ...at); };
const hold = async (selector, ms) => { const at = await middle(selector); await mouse('mousePressed', ...at); await sleep(ms); await mouse('mouseReleased', ...at); };
const key = async (name) => { for (const type of ['keyDown', 'keyUp']) await send('Input.dispatchKeyEvent', { type, key: name, code: { ' ': 'Space', Enter: 'Enter' }[name], text: name.length === 1 && type === 'keyDown' ? name : undefined, windowsVirtualKeyCode: { ' ': 32, Escape: 27 }[name] }); };
/** what went out since the last time */
const out = async () => { await sleep(60); return evaluate('asked.splice(0)'); };
const row = (origin, part = '') => `.target-row[data-origin="${origin}"] ${part}`;
const stop = (origin) => row(origin, '.stop-toggle.e_stop'), pause = (origin) => row(origin, '.stop-toggle.e_pause');
const pressed = (origin) => evaluate(`[...document.querySelectorAll(${JSON.stringify(row(origin, '.stop-toggle'))})].map((button) => button.getAttribute('aria-pressed'))`);
const one = (id, level) => ['e_stop/press', { id, level }, 'the gateway'], all = (level) => ['e_stop/press', { all: true, level }, 'the gateway'];
const targets = () => evaluate('[srfViz.host.reference(), srfViz.host.targets()]');
const toast = () => evaluate("document.querySelector('#toast').textContent");
const openMenu = async () => { await click('#target-button'); await until('the menu', "document.querySelector('.target-row .stop-toggle:not(:disabled)')"); };
try {
  await until('the page', 'Boolean(globalThis.srfViz)');
  await evaluate(`(() => {
    const words = (origin) => { const w = new srfViz.host.Writer(); w.u8(1); w.str('words\\0' + origin); w.u8(2); w.str('hi'); if (socket.readyState === 1) socket.onmessage({ data: w.result().buffer }); };
    globalThis.alive = new Set(${JSON.stringify([BEE, CAT, FOX, OWL])}); setInterval(() => alive.forEach(words), 100);
  })()`);
  await until('the reference', `srfViz.host.reference() === '${BEE}'`);
  // it is asked all the time, so that the menu knows it when it opens
  await until('a question', 'polls > 0');
  await openMenu();

  // one App, chosen or not, and the choice stays. All of them. No App in the call: the gateway itself does it
  await click(stop(CAT));
  assert.deepEqual([await out(), await targets()], [[one('44dd', '0')], [BEE, [BEE]]]);
  await until('E-STOP is on', `document.querySelector('${stop(CAT)}').getAttribute('aria-pressed') === 'true'`);
  assert.deepEqual(await pressed(CAT), ['false', 'true']);
  await click(pause(BEE));
  assert.deepEqual([await out(), await targets()], [[one('22bb', '1')], [BEE, [BEE]]]);
  await click('.target-menu-foot .stop-toggle.e_pause');
  await click('.target-menu-foot .stop-toggle.e_stop');
  assert.deepEqual(await out(), [all('1'), all('0')]);
  // beside a button, on one that cannot be reached and on an App without one: nothing, also not another choice
  await click(row(BEE, '.e-stop-text'));
  await click(stop(FOX));
  await click(row(OWL, '.e-stop-none'));
  assert.deepEqual([await out(), await targets()], [[], [BEE, [BEE]]]);

  // on: a click presses again, a second takes it off and lets go nothing else, half a second or a finger that slid away does not
  await sleep(100);
  await click(stop(BEE));
  assert.deepEqual(await out(), [one('22bb', '0')]);
  await sleep(100);
  const seen = await evaluate("robots[0].press");
  await hold(stop(BEE), 1150);
  assert.deepEqual(await out(), [['e_stop/reset', { id: '22bb', press: seen }, 'the gateway']]);
  await until('E-STOP is off', `document.querySelector('${stop(BEE)}').getAttribute('aria-pressed') === 'false'`);
  await hold(stop(BEE), 1150);  // off: a long press is a press
  assert.deepEqual(await out(), [one('22bb', '0')]);
  await sleep(100);
  await hold(stop(BEE), 500);
  assert.deepEqual(await out(), [one('22bb', '0')]);
  await sleep(100);
  const from = await middle(stop(BEE)), away = await middle('.target-menu-head');
  await mouse('mousePressed', ...from);
  await mouse('mouseMoved', ...away);
  await sleep(1100);
  await mouse('mouseReleased', ...away);
  assert.deepEqual(await out(), []);

  // pressed while everything changes: an App comes whose line is above, another browser pauses this one, targets change. The press still goes to the App under the finger
  await mouse('mousePressed', ...await middle(stop(CAT)));
  await evaluate(`alive.add('${ANT}'); press('44dd', '1'); srfViz.host.setTarget('${CAT}', true); 0`);
  await sleep(700);  // short of a hold, longer than a poll
  const [x, y] = await middle(stop(CAT));
  assert.equal(await evaluate(`Boolean(document.querySelector('${row(ANT)}'))`), false, 'nothing moves under the finger');
  await mouse('mouseReleased', x, y);
  assert.deepEqual(await out(), [one('44dd', '0')]);
  await until('the line above', `document.querySelector('${stop(ANT)}')`);
  assert.deepEqual(await evaluate("[...document.querySelectorAll('.target-row')].map((line) => line.dataset.origin)"), [ANT, BEE, CAT, FOX, OWL]);
  await evaluate(`srfViz.host.setTarget('${CAT}', false); 0`);

  // the same for the button for all, which stands under the lines
  await evaluate("alive.delete('" + ANT + "'); robots.forEach((robot) => Object.assign(robot, { level: '', resettable: false })); 0");
  await evaluate('socket.close(); 0');  // so that the line goes
  await until('four lines', `document.querySelectorAll('.target-row').length === 4 && document.querySelector('${stop(CAT)}:not(:disabled)')`);
  const foot = await middle('.target-menu-foot .stop-toggle.e_stop');
  await mouse('mousePressed', ...foot);
  await evaluate(`alive.add('${ANT}'); 0`);
  await sleep(700);
  await mouse('mouseReleased', ...foot);
  assert.deepEqual(await out(), [all('0')]);
  await until('the line above', `document.querySelector('${stop(ANT)}')`);

  // the menu is closed while a button is held to reset: the arm does not get its torque back. A press that is broken off goes out
  await until('E-STOP is on', `document.querySelector('${stop(BEE)}').getAttribute('aria-pressed') === 'true'`);
  const held = await middle(stop(BEE));
  await mouse('mousePressed', ...held);
  await sleep(200);
  await key('Escape');
  await sleep(1100);
  await mouse('mouseReleased', ...held);
  assert.deepEqual([await out(), await evaluate("document.querySelector('.target-menu')")], [[one('22bb', '0')], null]);
  await openMenu();
  await sleep(100);
  // so it is when the window is left or the tab hidden: once, and the release after it is nothing more. Off or on, never a reset
  for (const leave of ["dispatchEvent(new Event('blur'))", "document.dispatchEvent(new Event('visibilitychange'))"]) {
    for (const button of [pause(BEE), stop(CAT), stop(BEE)]) {
      const [id, level] = [button.includes(BEE) ? '22bb' : '44dd', button.includes('e_pause') ? '1' : '0'];
      const spot = await middle(button);
      await mouse('mousePressed', ...spot);
      await sleep(200);
      await evaluate(leave + '; 0');
      await sleep(1100);
      await mouse('mouseReleased', ...spot);
      assert.deepEqual(await out(), [one(id, level)], leave + button);
      await sleep(100);
    }
  }

  // the App under the mouse is gone, the reference is another one, the mouse slips a little: still the App that was pressed
  const spot = await middle(pause(CAT));
  await mouse('mousePressed', ...spot);
  await evaluate(`srfViz.host.setReference('${FOX}'); socket.close(); alive.delete('${CAT}'); 0`);
  await sleep(1500);
  await mouse('mouseMoved', spot[0] + 8, spot[1] + 5);
  await mouse('mouseReleased', spot[0] + 8, spot[1] + 5);
  assert.deepEqual(await out(), [one('44dd', '1')]);
  await until('its line is gone', `!document.querySelector('${row(CAT)}')`);
  await evaluate(`alive.add('${CAT}'); srfViz.host.setReference('${BEE}'); srfViz.host.selectNoTargets(); 0`);
  await until('its line', `document.querySelector('${stop(CAT)}:not(:disabled)')`);

  // the keys: of the line with the focus, ! and P for all. They choose nothing
  const focus = (selector) => evaluate(`document.querySelector('${selector}').focus()`);
  await focus(row(CAT));
  for (const name of ['e', 'p', '!', 'P']) await key(name);
  assert.deepEqual(await out(), [one('44dd', '0'), one('44dd', '1'), all('0'), all('1')]);
  await sleep(100);
  await key('r');
  assert.deepEqual((await out()).map(([method, { id }]) => [method, id]), [['e_stop/reset', '44dd']]);
  await until('reset', "!robots[1].level && document.querySelector('" + pause(CAT) + "').getAttribute('aria-pressed') === 'false'");
  await key('r');  // nothing to reset
  assert.deepEqual(await out(), []);
  // Ctrl+R is the browser's, and a key that is held down asks once
  await key('e');
  assert.deepEqual(await out(), [one('44dd', '0')]);
  await sleep(100);
  for (const more of ['ctrlKey', 'metaKey', 'altKey', 'repeat']) for (const name of ['r', 'e', 'p', '!', 'P']) await evaluate(`document.activeElement.dispatchEvent(new KeyboardEvent('keydown', { key: '${name}', ${more}: true, bubbles: true, cancelable: true })); 0`);
  assert.deepEqual(await out(), []);
  // a page that stood still for longer than a hold: a short press is no reset
  await evaluate(`(() => { const button = document.querySelector('${stop(CAT)}'), tell = (type) => button.dispatchEvent(new PointerEvent(type, { bubbles: true, pointerId: 1, clientX: button.getBoundingClientRect().x + 5, clientY: button.getBoundingClientRect().y + 5 })); tell('pointerdown'); setTimeout(() => tell('pointerup'), 150); for (const end = performance.now() + 1300; performance.now() < end;); })()`);
  await sleep(300);
  assert.deepEqual(await out(), [one('44dd', '0')]);
  await sleep(100);
  await key('r');
  await until('reset', "!robots[1].level && document.querySelector('" + pause(CAT) + "').getAttribute('aria-pressed') === 'false'");
  await out();
  // the keys on an App that cannot be reached or has no E-STOP: it says so
  for (const [line, name, said] of [[FOX, 'e', /E-STOP.*text of 55ee/], [OWL, 'p', /E-PAUSE/]]) {
    await focus(row(line));
    await key(name);
    assert.deepEqual(await out(), []);
    assert.match(await toast(), said);
  }
  await focus(stop(CAT));
  await key(' ');
  assert.deepEqual([await out(), await targets()], [[one('44dd', '0')], [BEE, [BEE]]]);

  // the focus is somewhere else while the menu is open: a stop is for the line that had it, or for all. A reset is for nobody, and what is typed is typed
  await sleep(100);
  await evaluate('document.activeElement.blur(); 0');
  for (const name of ['e', 'P', 'r']) await key(name);
  assert.deepEqual(await out(), [one('44dd', '0'), all('1')]);
  await focus('.target-menu-none');
  await key('!');
  assert.deepEqual(await out(), [all('0')]);
  await evaluate("document.querySelector('srf-viz-app-servers .add').click(); 0");
  for (const name of ['e', 'P', '!']) await key(name);
  assert.deepEqual([await out(), await evaluate("document.querySelector('srf-viz-app-servers [name=address]').value")], [[], 'eP!']);
  await evaluate("document.querySelector('srf-viz-app-servers .cancel').click(); 0");

  // nobody answers: it says so, and a press goes out all the same. The answer that does not come is told
  await evaluate('answers = false; 0');
  await until('unknown', `document.querySelector('${row(BEE, '.e-stop-text')}').innerText === 'unknown'`);
  assert.equal(await evaluate(`document.querySelector('${row(BEE, '.e-stop-text')}').title`), 'unknown');  // in one language
  await click(stop(BEE));
  assert.deepEqual(await out(), [one('22bb', '0')]);
  await until('it was not sent', "document.querySelector('#toast').textContent.includes('e_stop/press timeout')");
  await evaluate('answers = true; 0');

  // the line is lost: told at once, for one and for all, and nothing of it goes out when the line is back
  await sleep(700);
  await evaluate(`refuse = true; alive.delete('${ANT}'); socket.close(); 0`);
  await click('.target-menu-foot .stop-toggle.e_stop');
  await until('all: it was not sent', "document.querySelector('#toast').textContent.includes('websocket not connected')");
  assert.match(await toast(), /E-STOP/);
  await click('.target-menu-foot .stop-toggle.e_pause');
  await sleep(60);
  assert.match(await toast(), /E-PAUSE.*websocket not connected/);
  await evaluate('refuse = false; 0');
  await until('the line is back', 'socket.readyState === 1');
  await sleep(300);
  assert.deepEqual(await out(), []);

  // a line comes above the one with the focus: the focus stays, and the keys are still for that one
  await until('the lines again', `document.querySelector('${stop(CAT)}:not(:disabled)')`);
  assert.equal(await evaluate(`Boolean(document.querySelector('${row(ANT)}'))`), false, 'gone with the line');
  await focus(row(CAT));
  await evaluate("alive.add('" + ANT + "'); 0");
  await until('the line above', `document.querySelector('${stop(ANT)}:not(:disabled)')`);
  await key('e');
  await sleep(100);
  await key('r');
  assert.deepEqual((await out()).map(([method, { id }]) => [method, id]), [['e_stop/press', '44dd'], ['e_stop/reset', '44dd']]);

  // a finger on a phone, while a line comes above and another browser pauses this one: to the App under the finger
  await evaluate(`document.querySelector('#target-button').click(); alive.delete('${ANT}'); 0`);
  await send('Emulation.setDeviceMetricsOverride', { width: 390, height: 800, deviceScaleFactor: 1, mobile: true });
  await send('Emulation.setTouchEmulationEnabled', { enabled: true });
  await evaluate('socket.close(); 0');
  await until('four Apps', 'srfViz.host.apps().length === 4');
  const touch = (type, ...points) => send('Input.dispatchTouchEvent', { type, touchPoints: points.map(([x, y]) => ({ x, y })) });
  await openMenu();
  await touch('touchStart', await middle(stop(CAT)));
  await evaluate(`alive.add('${ANT}'); press('44dd', '1'); 0`);
  await sleep(700);
  await touch('touchEnd');
  assert.deepEqual(await out(), [one('44dd', '0')]);
  await until('the line above', `document.querySelector('${stop(ANT)}')`);
  await sleep(300);
  await touch('touchStart', await middle(stop(CAT)));
  await sleep(1150);
  await touch('touchEnd');
  assert.deepEqual((await out()).map(([method, { id }]) => [method, id]), [['e_stop/reset', '44dd']]);
  // a call comes in: the phone takes the finger away
  await sleep(300);
  await touch('touchStart', await middle(stop(CAT)));
  await touch('touchCancel');
  assert.deepEqual(await out(), [one('44dd', '0')]);

  assert.deepEqual(page.troubles, []);
  console.log('e-stop: one, all, held, drawn again under the mouse and the finger, closed, keys, no answer, no line');
} finally { await page.close(); await server.stop(); }
