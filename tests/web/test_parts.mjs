// The SWC elements of www/parts.js in a real Chrome, with a page made up here: node test_parts.mjs <srf_viz_web>
import assert from 'node:assert/strict';
import { hasChrome, open, sleep } from './browser.mjs';
import { gateway } from './gateway.mjs';

if (!hasChrome()) { console.log('skipped: no Chrome'); process.exit(77); }
const server = await gateway(process.argv[2], { www: new URL('../../www', import.meta.url).pathname });
const page = await open(server.url + '?lang=en');
const { evaluate } = page;
const NAME = '<img src=x onerror=globalThis.ran=1>{{= globalThis.ran = 1 }}';  // names come from other programs
try {
  for (let i = 0; i < 50 && !await evaluate('Boolean(document.querySelector("srf-topic-window .modal-body"))'); ++i) await sleep(100);

  // <srf-topic-window>
  await evaluate(`(() => {
    const end = (app) => ({ app, node: ${JSON.stringify(NAME)}, node_class: 'C', qos: 'reliable', stats: 'dropped 3', attention: true });
    const topic = { name: ${JSON.stringify(NAME)}, kind: 2, subscribed: true, stats: 'received 5' };
    globalThis.asked = [];
    globalThis.win = document.querySelector('srf-topic-window');
    globalThis.said = (selector) => [...win.querySelectorAll(selector)].map((node) => node.textContent);
    globalThis.last = { data: '{"a":[' + Array(40).fill('0.123456789') + ']}' };
    win.page = {
      topic: (name) => (name === topic.name ? topic : undefined), kindName: () => 'String', stats: () => ({ hz: 9.96, count: 5 }), message: () => last,
      detail: async () => ({ type: 'std_msgs/String', publishers: [end('robot#1')], subscriptions: [], unknown: ['silent#2'] }),
      subscribe: async (name, on) => { asked.push(['subscribe', on]); if (!on) throw new Error('no answer'); }, toast: (text) => asked.push(['toast', text]),
    };
    win.open(topic.name);
  })()`);
  await sleep(300);
  assert.equal(await evaluate('win.hidden'), false);
  assert.deepEqual(await evaluate("said('.title')"), [NAME]);
  assert.deepEqual(await evaluate("said('.topic-modal-row')"), ['kindString (2)', 'sourcecore', 'viz qosdefault', 'subscribedon', 'rate10.0 Hz', 'received5', 'queuereceived 5']);
  assert.deepEqual(await evaluate("said('.endpoint-title')"), ['Publishers (1) app · node · class', 'Subscribers (0) app · node · class']);
  assert.deepEqual(await evaluate("said('.endpoint-who > *')"), ['robot#1', NAME, 'C']);
  assert.deepEqual(await evaluate("said('.endpoint-note.attention')"), ['dropped 3', '? no answer from silent#2: its publishers and subscribers are unknown']);
  const message = await evaluate("said('pre')[0]");
  assert.ok(message.includes('0.123457,') && message.includes('… 40 in total'), message);

  await evaluate("win.querySelectorAll('input')[1].click(); last = { data: 'new' }");  // stands still while paused
  await sleep(700);
  assert.equal(await evaluate("said('pre')[0]"), message);
  await evaluate("win.querySelectorAll('input')[0].click()");  // refused: said, and the box shows what is true
  await sleep(200);
  assert.deepEqual(await evaluate('asked'), [['subscribe', false], ['toast', `topic ${NAME}: no answer`]]);
  assert.deepEqual(await evaluate("[...win.querySelectorAll('input')].map((box) => [box.checked, box.disabled])"), [[true, false], [true, false]]);

  await evaluate("document.dispatchEvent(new KeyboardEvent('keydown', { key: 'Escape' }))");
  assert.equal(await evaluate('win.hidden'), true);
  await evaluate("win.open('elsewhere')");  // a topic that this viewer did not register
  assert.deepEqual(await evaluate("[said('.topic-modal-row'), said('.topic-modal-toggle')]"), [['viznot registered, not received'], []]);
  await evaluate("win.querySelector('.topic-modal-row').click()");
  assert.equal(await evaluate('win.hidden'), false);
  await evaluate('win.click()');  // beside the card
  assert.equal(await evaluate('win.hidden'), true);
  await evaluate("win.open('elsewhere'); win.querySelector('.modal-close').click()");
  assert.equal(await evaluate('win.hidden'), true);

  // <srf-topic-list>
  await evaluate(`(() => {
    globalThis.asked = [];
    globalThis.list = document.createElement('srf-topic-list');
    globalThis.topics = [{ name: 'b', subscribed: true, stats: 'received 5', attention: true }, { name: ${JSON.stringify(NAME)}, subscribed: false }];
    globalThis.rows = () => [...list.children].filter((row) => !row.hidden).map((row) => [...row.querySelectorAll('span')].map((node) => node.textContent).join(' '));
    globalThis.boxes = () => [...list.querySelectorAll('input')].map((box) => [box.checked, box.disabled]);
    list.page = {
      meta: (topic) => 'kind ' + (topic.stats ?? ''), rate: (name) => (name === 'b' ? '9.9' : '-'), open: (name) => asked.push(['open', name]),
      subscribe: async (name, on) => { asked.push([on ? 'on' : 'off', name]); if (name === 'b') throw new Error('no answer'); }, toast: (text) => asked.push(['toast', text]),
    };
    document.body.append(list);
    list.show(topics);
  })()`);
  await sleep(300);
  assert.deepEqual(await evaluate('rows()'), [`${NAME} - kind `, 'b 9.9 kind received 5']);
  assert.deepEqual(await evaluate("[boxes(), [...list.children].map((row) => row.className), list.querySelectorAll('.attention').length]"), [[[false, false], [true, false]], ['topic off', 'topic'], 1]);
  await evaluate("list.querySelectorAll('input')[0].click(); list.querySelectorAll('input')[1].click()");  // the second is refused: said, and the box goes back
  await sleep(200);
  assert.deepEqual(await evaluate('asked'), [['on', NAME], ['off', 'b'], ['toast', 'topic b: no answer']]);
  assert.deepEqual(await evaluate('boxes()'), [[true, false], [true, false]]);
  await evaluate("asked = []; list.querySelector('.name').click()");
  assert.deepEqual(await evaluate('asked'), [['open', NAME]]);
  await evaluate("globalThis.kept = list.lastChild; list.show([...topics, { name: 'a', subscribed: true }])");  // sorted, and the line that was there stays the same element
  assert.deepEqual(await evaluate("[rows(), list.lastChild === kept, list.hide(new Set(['a'])), rows().length]"), [[`${NAME} - kind `, 'a - kind ', 'b 9.9 kind received 5'], true, 2, 2]);
  await evaluate('list.show(topics.slice(0, 1))');
  assert.deepEqual(await evaluate('rows()'), ['b 9.9 kind received 5']);

  // <srf-display-list>
  await evaluate(`(() => {
    globalThis.asked = [];
    globalThis.shown = document.createElement('srf-display-list');
    globalThis.boxes = () => [...shown.querySelectorAll('label')].map((line) => [line.textContent, line.querySelector('input').checked]);
    shown.page = { set: (key, on) => asked.push([key, on]) };
    document.body.append(shown);
    shown.add({ key: 'grid', label: 'Grid', color: 'rgb(1, 2, 3)' }, true);
    shown.add({ key: ${JSON.stringify(NAME)}, label: ${JSON.stringify(NAME)} }, false);
  })()`);
  await sleep(300);
  assert.deepEqual(await evaluate('boxes()'), [['Grid', true], [NAME, false]]);
  assert.deepEqual(await evaluate("[...shown.querySelectorAll('.swatch')].map((node) => node.style.backgroundColor)"), ['rgb(1, 2, 3)', '']);
  await evaluate("shown.querySelectorAll('label')[1].click(); shown.querySelector('input').click()");  // the name switches it too
  assert.deepEqual(await evaluate('asked'), [[NAME, true], ['grid', false]]);
  await evaluate("asked = []; shown.mark('grid', true); shown.mark('not listed', true)");  // from outside: shown, not asked again
  assert.deepEqual(await evaluate('[boxes(), asked]'), [[['Grid', true], [NAME, true]], []]);
  // and in the page itself: the box, the button above the map and the address say the same
  const grid = "[document.querySelector('#displays input[data-key=grid]').checked, document.querySelector('.view-tool[data-setting=grid]').classList.contains('active'), location.search.includes('displays=-grid')]";
  assert.deepEqual(await evaluate(grid), [true, true, false]);
  await evaluate("document.querySelector('#displays input[data-key=grid]').click()");
  await sleep(500);
  assert.deepEqual(await evaluate(grid), [false, false, true]);
  await evaluate("document.querySelector('.view-tool[data-setting=grid]').click()");
  await sleep(500);
  assert.deepEqual(await evaluate(grid), [true, true, false]);

  // <srf-diagnostics>
  await evaluate(`(() => {
    globalThis.view = document.createElement('srf-diagnostics');
    globalThis.robots = [
      { origin: 'pak#1', label: 'pak', level: 1, aggregated: true, items: [
        { status: { name: '/Sensors', level: 1 }, label: 'Sensors', depth: 0 },
        { status: { name: '/Sensors/lidar', level: 2, message: ${JSON.stringify(NAME)}, hardware_id: 'usb0', values: [{ key: 'rate', value: '0' }] }, label: 'lidar', depth: 1 }] },
      { origin: '', label: '', aggregated: false, items: [{ status: { name: 'viz', level: 3 }, label: 'viz', depth: 0 }] },
    ];
    document.body.append(view);
    view.show(robots);
  })()`);
  await sleep(300);
  const lines = "[...view.querySelectorAll('.diag-summary, .muted, summary, .msg, .kv')].map((node) => node.textContent)";
  const said = ['pak: WARN (agg) · Overall: no state (collected here)', 'pak', 'Sensors [WARN]', '-', 'lidar [ERROR]', NAME, 'hardware_id: usb0', 'rate = 0', 'viz [STALE]', '-'];
  assert.deepEqual(await evaluate(lines), said);
  assert.equal(await evaluate("view.querySelector('.diag-summary').style.color"), 'var(--warn)');
  await evaluate("view.querySelectorAll('summary')[1].click()");
  await sleep(200);
  await evaluate('view.show(robots)');  // drawn again every second: what was unfolded stays so
  assert.deepEqual(await evaluate("[...view.querySelectorAll('details')].map((node) => node.open)"), [false, true, false]);
  assert.deepEqual(await evaluate(lines), said);
  await evaluate('view.show([])');
  assert.deepEqual(await evaluate(lines), ['No diagnostics', 'No diagnostics']);

  assert.equal(await evaluate('globalThis.ran ?? 0'), 0, 'a name ran as a program');
  assert.deepEqual(page.troubles, []);
  await evaluate("(() => { try { new Function('1')(); } catch { /* swallowed, like in SWC */ } })()");  // the list above would have told
  await sleep(200);
  assert.ok(page.troubles.some((text) => text.includes('the script policy stopped eval')), 'nobody watches for eval');
  console.log('parts: topic window, topic list, display list, diagnostics');
} finally { await page.close(); await server.stop(); }
