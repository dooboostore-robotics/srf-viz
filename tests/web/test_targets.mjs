// Which Apps get the commands and which one is the reference: with a WebSocket made up here. Runs in a real Chrome: node test_targets.mjs <srf_viz_web> [www]
import assert from 'node:assert/strict';
import { hasChrome, open, sleep } from './browser.mjs';
import { gateway } from './gateway.mjs';

if (!hasChrome()) { console.log('skipped: no Chrome'); process.exit(77); }
const server = await gateway(process.argv[2], { www: process.argv[3] ?? new URL('../../artifacts/web', import.meta.url).pathname });
const [ANT, BEE, BEE2, FOX] = ['ant#11aa', 'bee#22bb', 'bee#33cc', 'fox#44dd'];
const start = async (query) => {
  const page = await open(server.url + '?lang=en&debug' + query, { before: `
    // false: no target is chosen (and the E-STOP is not asked for)
    globalThis.choosing = true;
    const every = setInterval;
    globalThis.setInterval = (act, ms, ...more) => every(ms === 500 ? () => { if (choosing) act(); } : act, ms, ...more);
    globalThis.WebSocket = class {
      static CONNECTING = 0; static OPEN = 1; static CLOSED = 3;
      readyState = 0; sent = [];
      constructor() { globalThis.socket = this; }
      send(data) { this.sent.push(data); }
      close() { this.readyState = 3; this.onclose?.({}); }
    };` });
  for (let i = 0; i < 80 && !await page.evaluate('Boolean(globalThis.srfViz)'); ++i) await sleep(100);
  await page.evaluate(`(() => {
    globalThis.host = srfViz.host;
    globalThis.told = []; for (const name of ['targetChanges', 'references']) host[name].subscribe(() => told.push(name));
    const say = (origin) => { const w = new host.Writer(); w.u8(1); w.str('words\\0' + origin); w.u8(2); w.str('hi'); socket.onmessage({ data: w.result().buffer }); };
    globalThis.alive = new Set(); setInterval(() => alive.forEach(say), 100);
    globalThis.texts = () => socket.sent.filter((item) => typeof item === 'string').map((item) => JSON.parse(item));
    // the Apps told to stand still: cmd_vel_teleop with nothing but zeros after the stamp
    globalThis.stopped = () => socket.sent.filter((item) => typeof item !== 'string').map((item) => new Uint8Array(item.buffer ?? item)).flatMap((bytes) => {
      const text = new TextDecoder().decode(bytes);
      return text.includes('cmd_vel_teleop') && bytes.slice(-48).every((byte) => byte === 0) ? text.match(/[a-z_]+#[0-9a-f]{4}/g) ?? ['everybody'] : [];
    });
    // the Apps of the commands to drive since the last look
    globalThis.driven = () => { const all = socket.sent.splice(0).filter((item) => typeof item !== 'string').map((item) => new TextDecoder().decode(new Uint8Array(item.buffer ?? item))); return all.filter((text) => text.includes('drive')).map((text) => text.match(/[a-z_]+#[0-9a-f]{4}/g) ?? ['everybody']); };
    globalThis.hear = (origin) => say(origin);
    globalThis.now = () => [host.reference(), host.targets(), new URLSearchParams(location.search).getAll('targets')];
    socket.readyState = 1; socket.onopen?.({});
    const asked = texts().find((item) => item.method === 'viz/self');
    socket.onmessage({ data: JSON.stringify({ id: asked.id, ok: true, result: { name: 'aaa_viz', id: 'ff00' } }) });
    return 0; })()`);
  return page;
};
const come = (page, ...origins) => page.evaluate(`${JSON.stringify(origins)}.forEach((origin) => alive.add(origin)); new Promise((ok) => setTimeout(ok, 900))`);
try {
  // nobody chose: the first App that is not this viewer, and nothing of it in the address
  let page = await start('');
  const now = () => page.evaluate('now()');
  // no App at all (a robot wired straight to it): everybody. An App but no target yet (up to half a second): nobody is driven or told, and it is said; calls wait for the target and go in their order, and are refused when none comes
  assert.deepEqual(await page.evaluate("[host.sendTwist('drive', 0.2, 0.1), driven()]"), [true, [['everybody']]]);
  assert.deepEqual(await page.evaluate("[host.sendString('say', 'hi'), host.sendJointState('move', ['j'], [1]), (host.rpc('one', {}, 50).catch(() => {}), texts().at(-1).method), socket.sent.splice(0).length]"), [true, true, 'one', 3]);
  const window = await page.evaluate(`(async () => {
    const gone = (call) => call.then(() => 'answered', (error) => (error.message.includes('No target yet') ? 'refused' : error.message)), asked = () => texts().filter(({ method }) => method && method !== 'app/info' && !method.startsWith('e_stop/')).map((item) => [item.method, item.app]), clear = () => { socket.sent.length = 0; };
    const out = {};
    choosing = false;
    hear('aaa_viz#ff00');
    clear();
    out.sent = [host.targets().length, host.sendTwist('drive', 0.2, 0.1), host.sendTwist('drive', 0.2, 0.1, 0, 0, []), host.sendString('say', 'hi'), host.sendJointState('move', ['j'], [1])];
    out.told = document.querySelector('#toast').textContent.includes('No target yet');
    const never = gone(host.rpc('never', {}, 50));
    out.many = (await host.rpcTargets('many')).map(({ origin, error }) => [origin, error instanceof Error]);
    out.nobody = socket.sent.length;
    host.stopArm();  // a stop does not wait
    host.sendString('say\\0${ANT}', 'hi'); host.rpc('own', {}, 50, '').catch(() => {}); host.rpc('that', {}, 50, '${ANT}').catch(() => {});  // who gets it is said: it goes
    out.named = [socket.sent.length, asked()];
    out.never = await never;
    clear();
    const calls = [host.rpc('topic/unsubscribe', { name: 'a' }, 50), host.setArmTorque(true), host.rpc('goal', {}, 50)];
    calls.forEach((call) => call.catch(() => {}));
    out.waiting = socket.sent.length;
    const later = host.references.subscribe(() => { host.rpc('told', {}, 50).catch(() => {}); });
    choosing = true;
    while (!host.reference()) await new Promise((ok) => setTimeout(ok, 20));
    later.unsubscribe();
    out.went = asked();
    return out;
  })()`);
  const VIZ = 'aaa_viz#ff00';
  assert.deepEqual(window, {
    sent: [0, false, false, false, false], told: true, many: [['', true]], nobody: 0, named: [4, [['arm/stop', null], ['own', null], ['that', ANT]]], never: 'refused',
    waiting: 0, went: [['topic/unsubscribe', VIZ], ['arm/set_torque', VIZ], ['goal', VIZ], ['told', VIZ]] });
  await come(page, 'aaa_viz#ff00');
  assert.deepEqual(await now(), ['aaa_viz#ff00', ['aaa_viz#ff00'], []]);
  await come(page, ANT, BEE, FOX);
  assert.deepEqual(await now(), [ANT, [ANT], []]);
  assert.deepEqual(await page.evaluate("texts().filter((item) => item.type === 'apps').at(-1).names"), ['ant']);

  // chosen by hand: in the address, the reference first. The last target stays, one that is taken out is stopped, and only that one
  await page.evaluate(`told.length = 0; host.setTarget('${BEE}', true); 0`);
  assert.deepEqual(await now(), [ANT, [ANT, BEE], ['ant', 'bee']]);
  assert.deepEqual(await page.evaluate('told'), ['targetChanges']);
  assert.deepEqual(await page.evaluate("texts().filter((item) => item.type === 'apps').at(-1).names"), ['ant', 'bee']);
  await page.evaluate(`host.setReference('bee'); 0`);
  assert.deepEqual(await now(), [BEE, [ANT, BEE], ['bee', 'ant']]);
  assert.deepEqual(await page.evaluate('stopped()'), []);
  await page.evaluate(`host.setTarget('${BEE}', false); 0`);
  assert.deepEqual([await now(), await page.evaluate('stopped()')], [[ANT, [ANT], ['ant']], [BEE]]);
  await page.evaluate(`host.setTarget('${ANT}', false); 0`);
  assert.deepEqual([await now(), await page.evaluate('stopped()')], [[ANT, [ANT], ['ant']], [BEE]]);
  await page.evaluate('socket.sent.length = 0; host.selectAllTargets(); 0');
  assert.deepEqual((await now())[1], ['aaa_viz#ff00', ANT, BEE, FOX]);
  await page.evaluate('host.selectNoTargets(); 0');
  assert.deepEqual([await now(), await page.evaluate('stopped().sort()')], [[ANT, [ANT], ['ant']], ['aaa_viz#ff00', BEE, FOX]]);

  // a row of the menu: that one alone
  await page.evaluate(`host.selectAllTargets(); socket.sent.length = 0; document.querySelector('#target-button').click(); 0`);
  await page.evaluate(`document.querySelector('.target-row[data-origin="${FOX}"] .target-name').click(); 0`);
  assert.deepEqual([await now(), await page.evaluate('stopped().sort()')], [[FOX, [FOX], ['fox']], ['aaa_viz#ff00', ANT, BEE]]);
  // a call without an App goes to the reference, one to the targets to each of them, never to everybody
  await page.evaluate(`host.setTarget('${ANT}', true); socket.sent.length = 0; host.rpc('one', {}, 50).catch(() => {}); host.rpcTargets('many', {}, 50); host.app.changeLang('ko'); 0`);
  assert.deepEqual(await page.evaluate("texts().filter((item) => ['one', 'many'].includes(item.method)).map((item) => [item.method, item.app])"), [['one', FOX], ['many', ANT], ['many', FOX]]);
  // so does driving; with a list, only those of the list
  assert.deepEqual(await page.evaluate(`driven(); [host.sendTwist('drive', 0.2, 0.1), host.sendTwist('drive', 0, 0, 0, 0, ['${BEE}']), driven()]`), [true, true, [[ANT, FOX], [BEE]]]);
  // an arm that does not answer, and a line that is cut: said on the page
  assert.deepEqual(await page.evaluate(`(async () => {
    const toast = () => document.querySelector('#toast').textContent, stopping = host.stopArm(), asked = texts().find((item) => item.method === 'arm/stop');
    socket.onmessage({ data: JSON.stringify({ id: asked.id, ok: false, error: 'no arm' }) });
    const answer = await stopping, arm = toast().includes('arm stop: no arm');
    socket.readyState = 3;
    const sent = host.sendTwist('drive', 0.2, 0.1), cut = toast().includes('Not connected');
    socket.readyState = 1;
    return [asked.app, answer, arm, sent, cut];
  })()`), [FOX, { success: false }, true, false, true]);
  // what is drawn, in which order and of which App: the targets, a map of one source, some only once
  await page.evaluate(`(() => {
    const drawn = globalThis.drawn = [], say = (name) => () => { drawn.push(name + ' ' + (host.drawingApp()?.name ?? '-')); };
    host.addOverlay({ key: 'last', order: 90, draw2d: say('last') });
    host.addOverlay({ draw2d: say('robot') });
    host.addOverlay({ order: 10, mapLayer: true, draw2d: say('map') });
    host.addOverlay({ order: 5, once: true, draw2d: say('once') });
    host.addOverlay({ order: 20, draw2d: say('taken away') })();
    host.view('map').activate(); })()`);
  const frame = () => page.evaluate(`(async () => { drawn.length = 0; while (drawn.filter((one) => one === 'once -').length < 3) await new Promise(requestAnimationFrame); const at = drawn.indexOf('once -'); return drawn.slice(at, drawn.indexOf('once -', at + 1)); })()`);
  assert.deepEqual(await frame(), ['once -', 'map ant', 'map fox', 'robot ant', 'robot fox', 'last ant', 'last fox']);
  await page.evaluate(`host.setMapSource('${BEE}'); 0`);
  assert.deepEqual((await frame()).slice(0, 3), ['once -', 'map bee', 'robot ant']);
  await page.evaluate("host.setMapSource('static'); 0");
  assert.deepEqual(await frame(), ['once -', 'robot ant', 'robot fox', 'last ant', 'last fox']);
  await page.evaluate("document.querySelector('.view-app:not(.focus) input').click()");  // not in this view
  assert.deepEqual([await frame(), await page.evaluate("new URLSearchParams(location.search).get('hide.map')")], [['once -', 'robot fox', 'last fox'], 'ant']);
  await page.evaluate("document.querySelector('.view-app-all input').click(); host.setMapSource(); 0");
  // one that is drawn once has a switch too
  assert.deepEqual(await page.evaluate(`(async () => {
    const away = ['on', 'off'].map((key) => host.addOverlay({ key, visible: key === 'on', once: true, draw2d: () => { drawn.push(key); } }));
    drawn.length = 0;
    while (!drawn.includes('on')) await new Promise(requestAnimationFrame);
    for (let i = 0; i < 5; ++i) await new Promise(requestAnimationFrame);
    away.forEach((remove) => remove());
    return drawn.includes('off');
  })()`), false);
  // what is not drawn of an App is in the address
  await page.evaluate(`host.setAppVisible('${ANT}', false); 0`);
  assert.equal(await page.evaluate("new URLSearchParams(location.search).get('off.ant')"), '*');
  assert.deepEqual(page.troubles, []);
  await page.close();

  // from the address: both when they come, the first is the reference. Started again (another id) it stays what it was, nobody is stopped
  page = await start('&targets=bee&targets=fox');
  await come(page, ANT);
  assert.deepEqual(await now(), [ANT, [ANT], ['bee', 'fox']]);
  await come(page, BEE, FOX);
  assert.deepEqual(await now(), [BEE, [ANT, BEE, FOX], ['bee', 'fox']]);
  await page.evaluate(`alive.delete('${BEE}'); alive.add('${BEE2}'); 0`);
  await sleep(7000);
  assert.deepEqual([await now(), await page.evaluate('stopped()'), await page.evaluate("host.apps().map((app) => app.origin)")], [[BEE2, [ANT, BEE2, FOX], ['bee', 'fox']], [], [ANT, BEE2, FOX]]);
  // two of one name: one of them is driven, and that one is stopped, whichever of the two is taken out
  await come(page, BEE);
  const [[, bee]] = await page.evaluate("driven(); host.sendTwist('drive', 0.2, 0.1); driven()");
  assert.ok([BEE, BEE2].includes(bee));
  await page.evaluate(`socket.sent.length = 0; host.setTarget('${bee === BEE ? BEE2 : BEE}', false); 0`);
  assert.deepEqual([(await now())[1], await page.evaluate('stopped()')], [[ANT, FOX], [bee]]);
  assert.deepEqual(page.troubles, []);
  await page.close();
  // a call that waits for its target does not go out after the line was cut
  page = await start('');
  assert.equal(await page.evaluate(`choosing = false; hear('aaa_viz#ff00'); (async () => { const call = host.rpc('goal').then(() => '', (error) => error.message); socket.close(); return call; })()`), 'No target yet. Try again in a moment.');
  await page.close();
  console.log('targets: by itself, by hand, stopped when taken out, calls, address, started again');
} finally { await server.stop(); }
