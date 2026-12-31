// What the page sends and how it takes what comes, with a WebSocket made up here: node test_connection.mjs <srf_viz_web> [www]
import assert from 'node:assert/strict';
import { hasChrome, open, sleep } from './browser.mjs';
import { FAKE_SOCKETS } from './fake_sockets.mjs';
import { gateway } from './gateway.mjs';

if (!hasChrome()) { console.log('skipped: no Chrome'); process.exit(77); }
const server = await gateway(process.argv[2], { www: process.argv[3] ?? new URL('../../artifacts/web', import.meta.url).pathname });
const page = await open(server.url + '?lang=en&debug', { before: FAKE_SOCKETS });
const { evaluate } = page;
try {
  for (let i = 0; i < 80 && !await evaluate('Boolean(globalThis.srfViz)'); ++i) await sleep(100);
  await evaluate(`(() => {
    globalThis.host = srfViz.host; globalThis.heard = [];
    globalThis.texts = () => last().sent.filter((item) => typeof item === 'string').map((item) => JSON.parse(item));
    globalThis.bytes = () => last().sent.filter((item) => typeof item !== 'string').map((item) => new TextDecoder().decode(item));
    globalThis.answer = (method, reply) => { const asked = texts().findLast((item) => item.method === method); last().say({ id: asked.id, ...reply }); };
    // a frame of text (kind 2) as the gateway writes it
    globalThis.frame = (topic, text, { type = 1, id } = {}) => { const w = new host.Writer(); w.u8(type); w.str(topic); w.u8(2); if (id !== undefined) w.u32(id); w.str(text); return w.result().buffer; };
    globalThis.part = (number, offset, total, piece) => { const all = new Uint8Array(13 + piece.length), view = new DataView(all.buffer); view.setUint8(0, 100); view.setUint32(1, number, true); view.setUint32(5, offset, true); view.setUint32(9, total, true); all.set(piece, 13); return all.buffer; };
    srfViz.topics.on('words', (message, origin) => heard.push([message.data, origin]), { allOrigins: true });
    return 0; })()`);

  // sent while connecting: kept, and goes out in order when it opens
  assert.deepEqual(await evaluate('Object.keys(last().lines)'), ['service', 'action']);  // the topics come last, when what they bring can be asked about
  assert.equal(await evaluate("host.sendString('early', 'one')"), true);
  assert.equal(await evaluate("host.rpc('gave/up', {}, 10).catch((error) => error.message)"), 'gave/up timeout');
  await evaluate("globalThis.early = host.rpc('early/rpc', { a: 1 }).then((value) => value.b); last().open(); 0");
  assert.deepEqual(await evaluate("[bytes().length, bytes()[0].includes('early'), texts().filter((item) => item.type).map((item) => item.type)[0], texts().find((item) => item.method === 'early/rpc').params, texts().find((item) => item.method === 'early/rpc').lang]"), [1, true, 'listen', { a: 1 }, 'en']);
  assert.equal(await evaluate("texts().some((item) => item.method === 'gave/up')"), false);  // the page said that it failed: it must not happen later

  // rpc: a result, an error, a message as the answer
  await evaluate("answer('early/rpc', { ok: true, result: { b: 2 } }); 0");
  assert.equal(await evaluate('early'), 2);
  await evaluate("globalThis.bad = host.rpc('bad').catch((error) => error.message); answer('bad', { ok: false, error: 'no such thing' }); 0");
  assert.equal(await evaluate('bad'), 'no such thing');
  assert.equal(await evaluate("host.rpc('slow', {}, 30).catch((error) => error.message)"), 'slow timeout');
  await evaluate("globalThis.whole = host.rpc('whole').then((value) => value.data); last().say(frame('big', 'as a message', { type: 6, id: texts().findLast((item) => item.method === 'whole').id })); 0");
  assert.equal(await evaluate('whole'), 'as a message');

  // each on its own socket, and a call says how many went out on the three before it: the gateway keeps that order
  assert.deepEqual(await evaluate(`(() => {
    const { topic, service, action } = last().lines, before = [topic, service, action].map((one) => one.sent.length), actions = document.querySelector('#app').simpleApplication.sim(Symbol.for('ActionService'));
    host.sendString('say', 'x'); host.rpc('first').catch(() => {}); actions.sendGoal('second').catch(() => {}); host.sendString('say', 'y'); host.rpc('third').catch(() => {});
    const calls = [service.sent.at(-2), action.sent.at(-1), service.sent.at(-1)].map((item) => JSON.parse(item));
    return calls.map(({ method, sent }) => [method, ...sent.map((count, i) => count - before[i])]);
  })()`), [['first', 1, 0, 0], ['second', 1, 1, 0], ['third', 2, 1, 1]]);
  // what moves a robot is marked, so that the gateway drops it when it comes after a stop: never a zero, nor what was not said to move
  assert.deepEqual(await evaluate(`(() => {
    const first = (run) => { run(); return last().lines.topic.sent.at(-1)[0]; };
    return [() => host.sendTwist('t', 0.1, 0), () => host.sendTwist('t', 0, 0, 0, -0.1), () => host.sendJointState('t', ['j'], [0]), () => host.sendString('t', 'x', { moves: true }), () => host.sendTwist('t', 0, 0), () => host.sendTwist('t', -0, 0, 0, 0, ['a#1']), () => host.sendString('t', 'x'), () => host.sendBinary('t', 12, [])].map(first);
  })()`), [101, 101, 101, 101, 2, 2, 2, 2]);

  // events of the server
  await evaluate("globalThis.stop = host.onEvent('hello', (params) => heard.push(['event', params.n])); last().say({ event: 'hello', params: { n: 1 } }); stop(); last().say({ event: 'hello', params: { n: 2 } }); 0");
  // messages: whose they are, what this viewer sent itself, broken ones
  await evaluate("last().say(frame('words\\0pak#12ab34', 'hi')); answer('viz/self', { ok: true, result: { name: 'viz', id: 'ff00' } }); 0");
  await sleep(20);
  await evaluate("last().say(frame('words', 'mine')); 0");
  assert.deepEqual(await evaluate('heard.splice(0)'), [['event', 1], ['hi', 'pak#12ab34'], ['mine', 'viz#ff00']]);

  // one listener that fails: the others hear, and what comes next too
  await evaluate("globalThis.gateway = document.querySelector('#app').simpleApplication.sim(Symbol.for('GatewayRepository')); globalThis.failed = []; addEventListener('error', (event) => { event.preventDefault(); failed.push(event.message); }); globalThis.broken = [gateway.frames.subscribe(() => { throw new Error('this listener'); }), gateway.frames.subscribe((frame) => heard.push(['after it', frame.topic]))]; last().say(frame('words\\0pak#12ab34', 'still')); last().say(frame('words\\0pak#12ab34', 'there')); broken.forEach((one) => one.unsubscribe()); new Promise((ok) => setTimeout(ok, 20))");
  assert.deepEqual(await evaluate('heard.splice(0)'), [['still', 'pak#12ab34'], ['after it', 'words'], ['there', 'pak#12ab34'], ['after it', 'words']]);
  assert.deepEqual(await evaluate('failed'), ['Uncaught Error: this listener', 'Uncaught Error: this listener']);

  // a large one in parts, another between them. A part that is not the next one ends it
  const big = "globalThis.whole = new Uint8Array(frame('words\\0pak#12ab34', 'x'.repeat(1000))); globalThis.cut = (from, to, number) => part(number, from, whole.length, whole.subarray(from, to));";
  await evaluate(big + "last().say(cut(0, 400, 1)); 0");
  assert.equal(await evaluate("host.receivingText('words').in.en"), 'to the screen: 39 %');
  assert.equal(await evaluate("host.receivingText('words', 'other#1') + host.receivingText('else')"), '');
  await evaluate("last().say(frame('other', 'small')); last().say(cut(400, 1000, 1)); last().say(cut(1000, whole.length, 1)); 0");
  assert.deepEqual(await evaluate("[heard.splice(0).map(([text]) => text.length), host.receivingText('words')]"), [[1000], '']);
  await evaluate("last().say(cut(0, 400, 2)); last().say(cut(600, whole.length, 2)); last().say(frame('words\\0pak#12ab34', 'anew')); last().say(cut(400, whole.length, 2)); 0");
  assert.deepEqual(await evaluate("[heard.splice(0), host.receivingText('words')]"), [[['anew', 'pak#12ab34']], '']);
  await evaluate("last().say({ type: 'incoming', items: [{ topic: 'words', origin: 'pak#12ab34', part: 0.5 }] }); 0");
  assert.equal(await evaluate("host.receivingText('words', 'pak#12ab34').in.en"), 'from the app: 50 %');
  await evaluate("last().say({ type: 'incoming', items: [] }); 0");

  // topics listened to only while somebody wants them
  const lists = "texts().filter((item) => item.type === 'listen').map((item) => [item.fresh, item.topics])";
  await evaluate("last().sent.length = 0; globalThis.offs = [1, 2].map(() => srfViz.topics.on('heavy', () => {}, { onDemand: true })); offs.forEach((off) => off()); offs[0](); 0");
  assert.deepEqual(await evaluate(lists), [[false, ['heavy']], [false, []]]);
  // what was held is old: a late listener does not get it
  await evaluate("last().say({ type: 'changed', topic: 'words', origin: 'pak#12ab34' }); srfViz.topics.on('words', (message) => heard.push(['late', message.data]), { allOrigins: true })(); 0");
  assert.deepEqual(await evaluate('heard.splice(0)'), [['late', 'mine']]);

  // two Apps with the same topic: who listens to the reference App gets only its values, and its last one when another becomes the reference
  await evaluate("globalThis.offs = [srfViz.topics.on('pose', (message, origin) => heard.push(['reference', message.data, origin])), srfViz.topics.on('pose', (message, origin) => heard.push(['all', message.data, origin]), { allOrigins: true })]; host.setReference('pak#12ab34'); last().say(frame('pose\\0pak#12ab34', 'a')); last().say(frame('pose\\0pa23#56cd78', 'b')); 0");
  assert.deepEqual(await evaluate('heard.splice(0)'), [['reference', 'a', 'pak#12ab34'], ['all', 'a', 'pak#12ab34'], ['all', 'b', 'pa23#56cd78']]);
  await evaluate("host.setReference('pa23#56cd78'); 0");
  assert.deepEqual(await evaluate("heard.splice(0).filter(([who]) => who !== 'words')"), [['reference', 'b', 'pa23#56cd78']]);
  await evaluate("host.setReference('pak#12ab34'); heard.splice(0); offs.forEach((off) => off()); last().say(frame('pose\\0pak#12ab34', 'c')); 0");
  assert.deepEqual(await evaluate('heard.splice(0)'), []);

  // one call to every target: each gets its own, and one that fails does not take the answer of the other
  await evaluate("host.selectAllTargets(); last().sent.length = 0; globalThis.each = host.rpcTargets('both', { a: 1 }).then((all) => all.map(({ origin, value, error }) => [origin, value?.b ?? error.message]).sort()); globalThis.calls = texts().filter((item) => item.method === 'both'); for (const { id, app } of calls) last().say(app.startsWith('pak') ? { id, ok: true, result: { b: 2 } } : { id, ok: false, error: 'no' }); 0");
  assert.deepEqual(await evaluate('calls.map(({ app, params }) => [app, params]).sort()'), [['pa23#56cd78', { a: 1 }], ['pak#12ab34', { a: 1 }], ['viz#ff00', { a: 1 }]]);
  assert.deepEqual(await evaluate('each'), [['pa23#56cd78', 'no'], ['pak#12ab34', 2], ['viz#ff00', 'no']]);
  // a call without an App is for the reference
  await evaluate("host.rpc('single').catch(() => {}); 0");
  assert.equal(await evaluate("texts().find((item) => item.method === 'single').app"), 'pak#12ab34');

  // an action of the page's own services: a goal goes to the reference, and its feedback comes until nobody wants it
  await evaluate("globalThis.lift = async (answer) => { const sent = host.sendGoal('lift', { up: 1 }, { feedback: ({ part }) => heard.push(part) }), { id } = texts().findLast((item) => item.method === 'lift'); last().say({ goal: id, feedback: { part: 0.1 } }); last().say({ id, ok: true, result: answer }); return { id, goal: await sent }; }; 0");
  assert.deepEqual(await evaluate(`(async () => {
    const one = await lift({ accepted: true, goal_id: 'g1' }), two = await lift({ accepted: true, goal_id: 'g2' });
    last().say({ goal: one.id, feedback: { part: 0.5 } });
    last().say({ goal: two.id, ok: false, error: 'too heavy' });
    last().say({ goal: two.id, feedback: { part: 0.9 } });  // it is over: nobody hears it
    last().say({ goal: one.id, ok: true, result: { height: 2 } });
    const refused = (await lift({ accepted: false, error: 'busy' })).goal, why = (goal) => goal.result.then(() => '', (error) => error.message);
    const { app, params } = texts().findLast((item) => item.method === 'lift');
    return [one.goal.goal_id, await one.goal.result, await why(two.goal), refused.accepted, await why(refused), heard.splice(0), app, params, last().lines.action.sent.filter((item) => JSON.parse(item).method === 'lift').length];
  })()`), ['g1', { height: 2 }, 'too heavy', false, 'busy', [0.1, 0.1, 0.5, 0.1], 'pak#12ab34', { up: 1 }, 3]);
  await evaluate("host.cancelGoal('lift/cancel', { goal_id: 'g1' }).catch(() => {}); globalThis.open = lift({ accepted: true, goal_id: 'g3' }).then(({ goal }) => goal.result).catch((error) => [error.name, error.message]); 0");
  assert.deepEqual(await evaluate("texts().findLast((item) => item.method === 'lift/cancel').params"), { goal_id: 'g1' });

  // the E-STOP asks the gateway itself, not the reference, and at once
  const toggle = () => evaluate("document.querySelector('#target-button').click(); 0");
  await toggle();
  await evaluate("document.querySelectorAll('.target-menu-foot .stop-toggle').forEach((button) => button.click()); 0");
  await toggle();
  assert.deepEqual(await evaluate("texts().filter((item) => item.method === 'e_stop/press').map(({ app, params }) => [app ?? 'the gateway', params])"), [['the gateway', { all: true, level: '1' }], ['the gateway', { all: true, level: '0' }]]);
  assert.equal(await evaluate("texts().some((item) => item.method?.startsWith('e_stop/') && item.app)"), false);

  // the robot goes and comes back: nothing old stays, everything is asked for again
  await evaluate("last().say({ type: 'robot', connected: true }); 0");
  const status = "[document.querySelector('#app-dot').className, document.querySelector('#ws-dot').className, document.querySelector('#offline-overlay').hidden, srfViz.apps.size()]";
  assert.deepEqual((await evaluate(status)).slice(0, 3), ['dot on', 'dot on', true]);
  await evaluate("last().sent.length = 0; last().say({ type: 'robot', connected: false }); 0");
  assert.deepEqual((await evaluate(status)).slice(0, 3), ['dot off', 'dot on', false]);
  assert.equal(await evaluate("srfViz.drawing.state().latest.size"), 0);
  await evaluate("last().say({ type: 'robot', connected: true }); 0");
  assert.deepEqual(await evaluate(lists), [[true, []]]);

  // the server goes: waiting calls end, sending says no, and it connects again and registers the topics of the plugins again
  await evaluate("globalThis.lost = host.rpc('lost').catch((error) => error.message); last().close(); 0");
  assert.equal(await evaluate('lost'), 'websocket closed');
  assert.deepEqual(await evaluate('open'), ['Disconnected', 'websocket closed']);  // the robot may still be at it
  assert.deepEqual(await evaluate("[host.sendString('late', 'x'), document.querySelector('#toast').textContent.includes('Not connected yet')]"), [false, true]);
  assert.equal(await evaluate("host.rpc('late').catch((error) => error.message)"), 'websocket not connected');
  assert.deepEqual((await evaluate(status)).slice(0, 3), ['dot off', 'dot off', false]);
  await sleep(1300);
  assert.equal(await evaluate('sockets.length'), 2);
  // what was said to a connection that never opened is not said to the next one: an old speed would drive the robot
  await evaluate("host.sendString('stale', 'x'); last().close(); 0");
  await sleep(1300);
  assert.equal(await evaluate('sockets.length'), 3);
  assert.equal(await evaluate('new Set(sockets.map(({ page }) => page)).size'), 3);
  await evaluate('last().open(); 0');
  assert.equal(await evaluate('bytes().length'), 0);
  assert.equal(await evaluate("texts().filter((item) => item.method === 'viz/self').length"), 1);
  // any one of the three goes: the page is not connected, the others are closed too, and it is said once
  for (const [index, line] of ['service', 'action', 'topic'].entries()) {
    assert.deepEqual(await evaluate(`(() => { let times = 0; const closed = gateway.closed.subscribe(() => { ++times; }), { lines } = last(); last().close('${line}'); closed.unsubscribe(); return [times, gateway.isOpen(), Object.values(lines).map(({ readyState }) => readyState)]; })()`), [1, false, [3, 3, 3]]);
    await sleep(1300);
    assert.equal(await evaluate('sockets.length'), 4 + index);
    await evaluate('last().open(); 0');
  }
  assert.deepEqual(page.troubles, []);

  // the reference chosen by hand stays when the one kept in the address connects later, and that one is no target beside it
  const kept = await open(server.url + '?lang=en&debug&targets=robot_b', { before: FAKE_SOCKETS });
  try {
    for (let i = 0; i < 80 && !await kept.evaluate('Boolean(globalThis.srfViz)'); ++i) await sleep(100);
    await kept.evaluate("globalThis.from = (origin) => { const w = new srfViz.host.Writer(); w.u8(1); w.str('words\\0' + origin); w.u8(2); w.str('x'); last().say(w.result().buffer); }; last().open(); from('robot_a#aa'); from('robot_c#cc'); 0");
    await sleep(1200);
    await kept.evaluate("srfViz.host.setReference('robot_c#cc'); from('robot_b#bb'); 0");
    await sleep(1200);
    assert.deepEqual(await kept.evaluate('[srfViz.host.reference(), srfViz.host.targets().length]'), ['robot_c#cc', 2]);
    // the topics on the left: of the chosen Apps only, one more chosen adds its own
    const listed = "[...document.querySelectorAll('#app-panels .app-panel')].map((panel) => [panel.dataset.app, panel.open, panel.querySelectorAll('.app-topic').length])";
    await kept.evaluate("document.querySelector('#target-button').click(); 0");
    const pick = (origin, part) => kept.evaluate(`document.querySelector('.target-row[data-origin="${origin}"] ${part}').click(); 0`);
    await pick('robot_a#aa', '.target-name');
    assert.deepEqual(await kept.evaluate(listed), [['robot_a#aa', true, 1]]);
    await pick('robot_b#bb', 'input');
    assert.deepEqual(await kept.evaluate(listed), [['robot_a#aa', true, 1], ['robot_b#bb', true, 1]]);
  } finally {
    await kept.close();
  }
  console.log('connection: early messages, rpc, events, parts, on demand, robot away, reconnect, three sockets, what moves, reference by hand');
} finally {
  await page.close();
  await server.stop();
}
