// Which Apps get the commands and which one is the reference: with a WebSocket made up here. Runs in a real Chrome: node test_targets.mjs <srf_viz_web> [www]
import assert from 'node:assert/strict';
import { hasChrome, open, sleep } from './browser.mjs';
import { FAKE_SOCKETS } from './fake_sockets.mjs';
import { gateway } from './gateway.mjs';

if (!hasChrome()) { console.log('skipped: no Chrome'); process.exit(77); }
const server = await gateway(process.argv[2], { www: process.argv[3] ?? new URL('../../artifacts/web', import.meta.url).pathname });
const [ANT, BEE, BEE2, FOX] = ['ant#11aa', 'bee#22bb', 'bee#33cc', 'fox#44dd'];
const start = async (query) => {
  const page = await open(server.url + '?lang=en&debug' + query, { before: FAKE_SOCKETS + `
    // false: no target is chosen (and the E-STOP is not asked for)
    globalThis.choosing = true;
    const every = setInterval;
    globalThis.setInterval = (act, ms, ...more) => every(ms === 500 ? () => { if (choosing) act(); } : act, ms, ...more);
` });
  for (let i = 0; i < 80 && !await page.evaluate('Boolean(globalThis.srfViz)'); ++i) await sleep(100);
  await page.evaluate(`(() => {
    globalThis.host = srfViz.host;
    globalThis.told = []; for (const name of ['targetChanges', 'references']) host[name].subscribe(() => told.push(name));
    const say = (origin) => { const w = new host.Writer(); w.u8(1); w.str('words\\0' + origin); w.u8(2); w.str('hi'); socket.say(w.result().buffer); };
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
    globalThis.socket = last(); socket.open();
    const asked = texts().find((item) => item.method === 'viz/self');
    socket.say({ id: asked.id, ok: true, result: { name: 'aaa_viz', id: 'ff00' } });
    return 0; })()`);
  return page;
};
const come = (page, ...origins) => page.evaluate(`${JSON.stringify(origins)}.forEach((origin) => alive.add(origin)); new Promise((ok) => setTimeout(ok, 900))`);
try {
  // nobody chose: the first App that is not this viewer, and nothing of it in the address
  let page = await start('');
  const now = () => page.evaluate('now()');
  // no App at all (a robot wired straight to it): everybody. An App but no target yet (up to half a second): nobody is driven or told, and it is said; calls wait for the target and go in their order, and are refused when none comes
  assert.deepEqual(await page.evaluate("[host.publishTwistToTargets('drive', 0.2, 0.1), driven()]"), [true, [['everybody']]]);
  assert.deepEqual(await page.evaluate("socket.sent.length = 0, [host.publishString('say', 'hi'), host.publishJointState('move', ['j'], [1]), (host.callService('one', {}, { timeoutMs: 50 }).catch(() => {}), texts().at(-1).method), socket.sent.splice(0).length]"), [true, true, 'one', 3]);
  const window = await page.evaluate(`(async () => {
    const gone = (call) => call.then(() => 'answered', (error) => (error.message.includes('No target yet') ? 'refused' : error.message)), asked = () => texts().filter(({ method }) => method && !['app/info', 'topic/list'].includes(method) && !method.startsWith('e_stop/')).map((item) => [item.method, item.app]), clear = () => { socket.sent.length = 0; }, count = () => asked().length + socket.sent.filter((item) => typeof item !== 'string').length;  // not what the page asks by itself
    const out = {};
    choosing = false;
    hear('aaa_viz#ff00');
    clear();
    out.sent = [host.targets().length, host.publishTwistToTargets('drive', 0.2, 0.1), host.publishTwistToTargets('drive', 0.2, 0.1, 0, 0, []), host.publishString('say', 'hi'), host.publishJointState('move', ['j'], [1])];
    out.told = document.querySelector('#toast').textContent.includes('No target yet');
    const never = gone(host.callService('never', {}, { timeoutMs: 50 }));
    out.many = (await host.callServiceToTargets('many')).map(({ origin, error }) => [origin, error instanceof Error]);
    out.nobody = count();
    host.stopArm();  // a stop does not wait
    host.publishString('say\\0${ANT}', 'hi'); host.callService('own', {}, { timeoutMs: 50, app: '' }).catch(() => {}); host.callService('that', {}, { timeoutMs: 50, app: '${ANT}' }).catch(() => {});  // who gets it is said: it goes
    out.named = [count(), asked()];
    out.never = await never;
    clear();
    const calls = [host.callService('topic/unsubscribe', { name: 'a' }, { timeoutMs: 50 }), host.setArmTorque(true), host.callService('goal', {}, { timeoutMs: 50 })];
    calls.forEach((call) => call.catch(() => {}));
    out.waiting = count();
    const later = host.references.subscribe(() => { host.callService('told', {}, { timeoutMs: 50 }).catch(() => {}); });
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
  await page.evaluate(`host.setTarget('${ANT}', true); socket.sent.length = 0; host.callService('one', {}, { timeoutMs: 50 }).catch(() => {}); host.callServiceToTargets('many', {}, { timeoutMs: 50 }); host.app.changeLang('ko'); 0`);
  assert.deepEqual(await page.evaluate("texts().filter((item) => ['one', 'many'].includes(item.method)).map((item) => [item.method, item.app])"), [['one', FOX], ['many', ANT], ['many', FOX]]);
  // so does driving; with a list, only those of the list
  assert.deepEqual(await page.evaluate(`driven(); [host.publishTwistToTargets('drive', 0.2, 0.1), host.publishTwistToTargets('drive', 0, 0, 0, 0, ['${BEE}']), driven()]`), [true, true, [[ANT, FOX], [BEE]]]);
  // an arm that does not answer, and a line that is cut: said on the page
  assert.deepEqual(await page.evaluate(`(async () => {
    const toast = () => document.querySelector('#toast').textContent, stopping = host.stopArm(), asked = texts().find((item) => item.method === 'arm/stop');
    socket.say({ id: asked.id, ok: false, error: 'no arm' });
    const answer = await stopping, arm = toast().includes('arm stop: no arm');
    socket.lines.topic.readyState = 3;
    const sent = host.publishTwistToTargets('drive', 0.2, 0.1), cut = toast().includes('Not connected');
    socket.lines.topic.readyState = 1;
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

  // from the address: both when they come, the first is the reference, and the one that stood in for them leaves, without a stop. Started again (another id) it stays what it was, nobody is stopped
  page = await start('&targets=bee&targets=fox');
  await come(page, ANT);
  assert.deepEqual(await now(), [ANT, [ANT], ['bee', 'fox']]);
  await come(page, BEE, FOX);
  assert.deepEqual(await now(), [BEE, [BEE, FOX], ['bee', 'fox']]);
  await page.evaluate(`alive.delete('${BEE}'); alive.add('${BEE2}'); 0`);
  await sleep(7000);
  assert.deepEqual([await now(), await page.evaluate('stopped()'), await page.evaluate("host.apps().map((app) => app.origin)")], [[BEE2, [BEE2, FOX], ['bee', 'fox']], [], [ANT, BEE2, FOX]]);
  // two of one name: one of them is driven, and that one is stopped, whichever of the two is taken out
  await come(page, BEE);
  const [[bee]] = await page.evaluate("driven(); host.publishTwistToTargets('drive', 0.2, 0.1); driven()");
  assert.ok([BEE, BEE2].includes(bee));
  await page.evaluate(`socket.sent.length = 0; host.setTarget('${bee === BEE ? BEE2 : BEE}', false); 0`);
  assert.deepEqual([(await now())[1], await page.evaluate('stopped()')], [[FOX], [bee]]);
  assert.deepEqual(page.troubles, []);
  await page.close();
  // a person has used it: the one that stood in stays, alone, and the cancel reaches it. A press in the header, on the left or on a tab is no use of it
  const press = (where) => `document.querySelector('${where}').dispatchEvent(new PointerEvent('pointerdown', { bubbles: true, composed: true }))`;
  for (const [what, act, stays] of [
    ['a panel', press('#control-panel-panels'), true],
    ['the view', "document.querySelector('#view-panels').dispatchEvent(new WheelEvent('wheel', { bubbles: true }))", true],
    ['a window of a panel', "document.body.append(Object.assign(document.createElement('dialog'), { id: 'mine' })); " + press('#mine'), true],
    ['a key', "document.body.dispatchEvent(new KeyboardEvent('keydown', { key: 'w', bubbles: true }))", true],
    ['Ctrl+C, and Ctrl is let go first', "for (const [type, key, ctrlKey] of [['keydown', 'Control', true], ['keydown', 'c', true], ['keyup', 'Control', false], ['keyup', 'c', false], ['keydown', 'Shift', false], ['keydown', 'Tab', false], ['keyup', 'Tab', false]]) document.body.dispatchEvent(new KeyboardEvent(type, { key, code: key, ctrlKey, bubbles: true }))", false],
    ['a key in the header', "document.querySelector('#target-button').dispatchEvent(new KeyboardEvent('keydown', { key: 'Enter', bubbles: true, composed: true }))", false],
    ['a key on the left', "document.querySelector('#left').dispatchEvent(new KeyboardEvent('keydown', { key: 'a', bubbles: true, composed: true }))", false],
    ['driven by a gamepad', "host.publishTwistToTargets('drive', 0.2, 0)", true],
    ['a stop', "host.publishTwistToTargets('drive', 0, 0)", false],
    ['the header', press('#target-button'), false],
    ['the left side', press('#left'), false],
    ['a tab', press('#view-tabs'), false],
  ]) {
    page = await start('&targets=fox&targets=bee');
      await come(page, ANT);
    await page.evaluate(`${act}; host.sendGoal('go', {}, { timeoutMs: 50 }).catch(() => {}); 0`);
    await come(page, BEE, FOX);
    await page.evaluate("socket.sent.length = 0; host.cancelGoalToTargets('go/cancel'); 0");
    assert.deepEqual([await now(), await page.evaluate("[texts().filter(({ method }) => method === 'go/cancel').map(({ app }) => app), stopped()]")],
      stays ? [[ANT, [ANT], ['fox', 'bee']], [[ANT], []]] : [[FOX, [BEE, FOX], ['fox', 'bee']], [[BEE, FOX], []]], what);
    assert.deepEqual(page.troubles, []);
    await page.close();
  }
  // the one that was used turns out to receive nothing (a router): the one of the address is the target again
  page = await start('&targets=fox');
  await come(page, ANT);
  await page.evaluate(`${press('#control-panel-panels')}; 0`);
  await come(page, FOX, BEE);
  assert.deepEqual((await now()).slice(0, 2), [ANT, [ANT]]);
  await page.evaluate(`for (const { id, method, params } of texts()) if (method === 'app/info' && params.app === '${ANT}') socket.say({ id, ok: true, result: { receives: 0 } }); 0`);
  await sleep(700);
  assert.deepEqual(await now(), [FOX, [FOX], ['fox']]);
  await page.close();
  // a robot that is started again or leaves receives nothing for a while: chosen or used, it stays the target, and what is held down does not go to the other one
  const ANT2 = 'ant#55ee', tell = (receives) => `globalThis.receives = ${JSON.stringify(receives)}; 0`;
  const answers = "globalThis.answered = new Set(); setInterval(() => { for (const { id, method, params } of texts()) if (method === 'app/info' && params.app in receives && !answered.has(id)) { answered.add(id); socket.say({ id, ok: true, result: { receives: receives[params.app] } }); } }, 50); 0";
  for (const [what, act] of [['used', press('#control-panel-panels')], ['chosen', `host.setReference('${ANT}')`]]) {
    for (const [fate, there] of [['started again', ANT2], ['gone', ANT]]) {
      page = await start('');
      await page.evaluate(tell({ [ANT]: 3, [BEE]: 3 }));
      await page.evaluate(answers);
      await come(page, ANT, BEE);
      await page.evaluate(`${act}; 0`);
      await page.evaluate(tell({ [ANT]: 0, [ANT2]: 0, [BEE]: 3 }));
      if (there === ANT) await sleep(5500);  // it is asked again before it goes
      await page.evaluate(`alive.delete('${ANT}'); if ('${there}' === '${ANT2}') alive.add('${ANT2}'); 0`);
      await sleep(7000);
      assert.deepEqual([(await now()).slice(0, 2), await page.evaluate("driven(); host.publishTwistToTargets('drive', 0.2, 0.1); driven()")], [[there, [there]], [[there]]], `${what}, ${fate}`);
      await page.evaluate("socket.say({ type: 'robot', connected: false }); socket.say({ type: 'robot', connected: true }); 0");  // the gateway lost every App: the other one is back first
      await sleep(1000);
      assert.deepEqual((await now()).slice(0, 2), [there, [there]], `${what}, ${fate}, the other one is back first`);
      await page.close();
    }
  }
  // the one of the address is met while it starts
  page = await start('&targets=ant');
  await page.evaluate(tell({ [ANT]: 0, [BEE]: 3 }));
  await page.evaluate(answers);
  await come(page, ANT, BEE);
  await sleep(1500);
  assert.deepEqual(await now(), [ANT, [ANT], ['ant']]);
  await page.close();
  // chosen by hand while the one of the address is not there: that one does not come back beside it, and it is gone from the address
  const row = (origin) => `(async () => { document.querySelector('#target-button').click(); const name = '.target-row[data-origin="${origin}"] .target-name'; while (!document.querySelector(name)) await new Promise(requestAnimationFrame); document.querySelector(name).click(); })()`;
  for (const [what, act, targets, chosen] of [
    ['its row', row(ANT), [ANT], ['ant']],
    ['none', 'host.selectNoTargets()', [ANT], ['ant']],
    ['the reference', `host.setReference('${ANT}')`, [ANT], ['ant']],
    ['one more', `host.setTarget('${FOX}', true)`, [ANT, FOX], ['ant', 'fox']],
    ['all', 'host.selectAllTargets()', [ANT, FOX], ['ant', 'fox']],
  ]) {
    page = await start('&targets=bee');
    await come(page, ANT, FOX);
    await page.evaluate(`(async () => { await (${act}); return 0; })()`);
    await come(page, BEE);
    assert.deepEqual(await now(), [ANT, targets, chosen], what);
    await page.close();
  }
  // of two in the address the first one came later: the reference does not move away from the one that is used. Pressed before a target is chosen: chosen at once. Only this viewer is there: nothing to use yet
  page = await start('&targets=fox&targets=bee');
  await come(page, VIZ);
  await page.evaluate(`${press('#control-panel-panels')}; 0`);
  await come(page, BEE);
  await page.evaluate(`${press('#control-panel-panels')}; 0`);
  await come(page, FOX);
  assert.deepEqual(await now(), [BEE, [BEE, FOX], ['fox', 'bee']]);
  await page.close();
  page = await start('&targets=bee');
  // a cancel or a stop goes out before a target is chosen: what waits for the target does not follow it
  assert.deepEqual(await page.evaluate(`(async () => {
    choosing = false; hear('${ANT}');
    const after = {};
    for (const [name, stop] of Object.entries({ cancelGoalToTargets: () => host.cancelGoalToTargets('go/cancel'), cancelGoal: () => { host.cancelGoal('go/cancel').catch(() => {}); }, stopArm: () => host.stopArm(), e_stop: () => document.querySelector('.target-menu-foot .stop-toggle').click() })) {
      if (name === 'e_stop') {
        document.querySelector('#target-button').click();
        while (!document.querySelector('.target-menu-foot .stop-toggle')) await new Promise((ok) => setTimeout(ok, 20));
      }
      const goal = host.sendGoal('go').then(() => 'sent', () => 'refused');
      stop();
      after[name] = await Promise.race([goal, new Promise((ok) => setTimeout(ok, 300, 'waits'))]);
    }
    document.querySelector('#target-button').click();
    return after;
  })()`), { cancelGoalToTargets: 'refused', cancelGoal: 'refused', stopArm: 'refused', e_stop: 'refused' });
  await page.evaluate(`${press('#control-panel-panels')}; 0`);
  assert.deepEqual((await now()).slice(0, 2), [ANT, [ANT]]);
  await page.evaluate('choosing = true; 0');
  await come(page, BEE);
  assert.deepEqual((await now()).slice(0, 2), [ANT, [ANT]]);
  await page.close();
  // a call that waits for its target does not go out after the line was cut
  page = await start('');
  assert.equal(await page.evaluate(`choosing = false; hear('aaa_viz#ff00'); (async () => { const call = host.callService('goal').then(() => '', (error) => error.message); socket.close(); return call; })()`), 'No target yet. Try again in a moment.');
  await page.close();
  console.log('targets: by itself, by hand, stopped when taken out, calls, address, started again, gone');
} finally { await server.stop(); }
