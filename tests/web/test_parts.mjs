// The SWC elements of src/web/front/src in a real Chrome, with a page made up here: node test_parts.mjs <srf_viz_web>
import assert from 'node:assert/strict';
import { hasChrome, open, sleep } from './browser.mjs';
import { gateway } from './gateway.mjs';

if (!hasChrome()) { console.log('skipped: no Chrome'); process.exit(77); }
const server = await gateway(process.argv[2], { www: new URL('../../artifacts/web', import.meta.url).pathname });
const page = await open(server.url + '?lang=en&debug');
const { evaluate } = page;
const NAME = '<img src=x onerror=globalThis.ran=1>{{= globalThis.ran = 1 }}';  // names come from other programs
try {
  // its text, of the two languages the one that is shown
  await evaluate("globalThis.seen = (node) => (node.nodeType === 3 ? node.data : node.lang && node.lang !== document.documentElement.lang ? '' : [...node.childNodes].map(seen).join('')); 0");
  for (let i = 0; i < 50 && !await evaluate('Boolean(globalThis.srfViz?.host.plugin("diagnostics") && document.querySelector("srf-viz-topic-window .modal-body"))'); ++i) await sleep(100);

  // say(): a new text keeps the spans, so a value that changes between press and release is still clicked
  assert.deepEqual(await evaluate(`import('/i18n.js').then(({ say, t }) => {
    const node = say(document.createElement('div'), t(() => '1 <b>')), spans = [...node.children];
    say(node, t((tr) => '2 & ' + tr('srf-viz.common.pause')));
    const now = [...node.children];
    return [now.length === spans.length && now.every((span, i) => span === spans[i]), now.map((span) => span.lang + ':' + span.textContent), say(node, 'plain').childElementCount, node.textContent];
  })`), [true, ['en:2 & Pause', 'ko:2 & 멈춤'], 0, 'plain']);

  // DeviceStatus: a status that is there already comes inside subscribe, and is told once its owner has it
  assert.deepEqual(await evaluate(`import('/plugins/device_status.js').then(async ({ DeviceStatus }) => {
    const told = [], topics = [], says = (level) => ({ header: { stamp: level }, status: [{ name: 'D', level, values: [{ key: 'k', value: 'v' + level }] }] });
    const host = { subscribe: (_, heard) => { topics.push(heard); heard(says(1)); }, references: { subscribe() {} } };
    let status;
    status = new DeviceStatus(host, 'D', (_, stamp) => told.push(stamp + (status?.value('k') ?? ' too early')));
    await 0;
    topics[0](says(2));
    return told;
  })`), ['1v1', '2v2']);

  // <srf-viz-topic-window>
  await evaluate(`(() => {
    const end = (app) => ({ app, node: ${JSON.stringify(NAME)}, node_class: 'C', qos: 'reliable', stats: 'dropped 3', attention: true });
    const topic = { name: ${JSON.stringify(NAME)}, kind: 2, subscribed: true, stats: 'received 5' };
    globalThis.asked = [];
    globalThis.win = document.querySelector('srf-viz-topic-window');
    globalThis.service = (name) => document.querySelector('#app').simpleApplication.sim(Symbol.for(name));
    const catalog = service('TopicCatalogService'), details = service('TopicDetailService'), state = service('DrawingService').state();
    globalThis.show = (name) => details.open(name);
    globalThis.said = (selector) => [...win.querySelectorAll(selector)].filter((node) => node.checkVisibility()).map(seen);
    globalThis.last = { data: '{"a":[' + Array(40).fill('0.123456789') + ']}' };
    catalog.get = (name) => (name === topic.name ? topic : undefined);
    catalog.subscribe = async (name, on) => { asked.push(['subscribe', on]); if (!on) throw new Error('no answer'); };
    details.ask = async () => ({ type: 'std_msgs/String', publishers: [end('robot#1')], subscriptions: [], unknown: ['silent#2'] });
    service('AppService').everyone.stats.get = (name) => (name === topic.name ? { hz: 9.96, count: 5 } : undefined);
    state.latest.get = (name) => (name === topic.name ? last : undefined);
    service('NoticeService').show = (text) => asked.push(['toast', text]);
    show(topic.name);
  })()`);
  for (let i = 0; i < 50 && !await evaluate("(said('pre')[0] ?? '').includes('in total') && said('.endpoint-title').length"); ++i) await sleep(100);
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
  await evaluate("show('elsewhere')");  // a topic that this viewer did not register
  assert.deepEqual(await evaluate("[said('.topic-modal-row'), said('.topic-modal-toggle')]"), [['viznot registered, not received'], []]);
  await evaluate("win.querySelector('.topic-modal-name').click()");
  assert.equal(await evaluate('win.hidden'), false);
  await evaluate('win.click()');  // beside the card
  assert.equal(await evaluate('win.hidden'), true);
  await evaluate("show('elsewhere'); win.querySelector('.modal-close').click()");
  assert.equal(await evaluate('win.hidden'), true);

  // <srf-viz-topic-list>
  await evaluate(`(() => {
    globalThis.asked = [];
    globalThis.list = document.querySelector('srf-viz-topic-list');
    const catalog = service('TopicCatalogService');
    service('AppTopicService').shown = () => new Set();
    globalThis.fill = (topics) => { catalog.all = () => [...topics]; catalog.changes.next(); };
    globalThis.topics = [{ name: 'b', subscribed: true, kind: 2, stats: 'dropped 3', stats_short: 'received 5', attention: true }, { name: ${JSON.stringify(NAME)}, kind: 2, subscribed: false }];
    globalThis.lines = () => [...list.querySelector('.topics').children];
    globalThis.rows = () => lines().filter((row) => !row.hidden).map((row) => [...row.querySelectorAll('span')].map((node) => node.textContent).join(' '));
    globalThis.boxes = () => [...list.querySelectorAll('input')].map((box) => [box.checked, box.disabled]);
    service('AppService').everyone.stats.get = (name) => (name === 'b' ? { hz: 9.9, count: 5 } : undefined);
    service('TopicDetailService').open = (name) => asked.push(['open', name]);
    catalog.subscribe = async (name, on) => { asked.push([on ? 'on' : 'off', name]); if (name === 'b') throw new Error('no answer'); };
    fill(topics);
  })()`);
  await sleep(300);
  assert.deepEqual(await evaluate('rows()'), [`${NAME} - String · core`, 'b 9.9 received 5 · String · core']);
  assert.deepEqual(await evaluate("[boxes(), lines().map((row) => row.className), list.querySelectorAll('.attention').length]"), [[[false, false], [true, false]], ['topic off', 'topic'], 1]);
  await evaluate("list.querySelectorAll('input')[0].click(); list.querySelectorAll('input')[1].click()");  // the second is refused: said, and the box goes back
  await sleep(200);
  assert.deepEqual(await evaluate('asked'), [['on', NAME], ['off', 'b'], ['toast', 'topic b: no answer']]);
  assert.deepEqual(await evaluate('boxes()'), [[true, false], [true, false]]);
  await evaluate("asked = []; list.querySelector('.name').click()");
  assert.deepEqual(await evaluate('asked'), [['open', NAME]]);
  await evaluate("globalThis.kept = lines().at(-1); fill([...topics, { name: 'a', kind: 2, subscribed: true }])");  // sorted, and the line that was there stays the same element
  assert.deepEqual(await evaluate("[rows(), lines().at(-1) === kept]"), [[`${NAME} - String · core`, 'a - String · core', 'b 9.9 received 5 · String · core'], true]);
  await evaluate("service('AppTopicService').shown = () => new Set(['a']); list.sort()");  // it is under its App
  assert.equal(await evaluate('rows().length'), 2);
  await evaluate("service('AppTopicService').shown = () => new Set(); fill(topics.slice(0, 1))");
  assert.deepEqual(await evaluate('rows()'), ['b 9.9 received 5 · String · core']);
  await evaluate("for (const name of ['all', 'get', 'subscribe']) delete service('TopicCatalogService')[name]; delete service('NoticeService').show; delete service('TopicDetailService').open; delete service('AppTopicService').shown; service('TopicCatalogService').refresh()");

  // the grid: the button above the map and the address say the same
  const grid = "[document.querySelector('.view-tool[data-setting=grid]').classList.contains('active'), location.search.includes('displays=-grid')]";
  assert.deepEqual(await evaluate(grid), [true, false]);
  await evaluate("document.querySelector('.view-tool[data-setting=grid]').click()");
  await sleep(500);
  assert.deepEqual(await evaluate(grid), [false, true]);
  await evaluate("document.querySelector('.view-tool[data-setting=grid]').click()");
  await sleep(500);
  assert.deepEqual(await evaluate(grid), [true, false]);

  // <srf-viz-view-tabs>: what the views say
  await evaluate(`(() => {
    const { host } = srfViz, strip = document.querySelector('#view-tabs');
    globalThis.strip = strip;
    globalThis.heard = [];
    globalThis.tabs = () => [...strip.querySelectorAll('.view-tab')].filter((tab) => 'abc'.includes(tab.dataset.view)).map((tab) => [tab.dataset.view, seen(tab), tab.hidden, tab.classList.contains('active')]);
    globalThis.menu = () => { const open = document.querySelector('.view-add-menu'); return [open && [...open.children].map(seen), strip.querySelector('.view-add').getAttribute('aria-expanded')]; };
    globalThis.a = host.addView({ id: 'a', title: 'A' });
    globalThis.b = host.addView({ id: 'b', title: ${JSON.stringify(NAME)}, closable: false });
    globalThis.c = host.addView({ id: 'c', title: ${JSON.stringify(NAME)}, open: false });
    for (const [name, view] of Object.entries({ a, b, c })) view.visibility.subscribe((on) => heard.push(name + (on ? '+' : '-')));
    b.tab.addEventListener('click', () => heard.push('plugin ' + b.panel.classList.contains('active')));
    a.activate();
  })()`);
  assert.deepEqual(await evaluate('tabs()'), [['a', 'A×', false, true], ['b', NAME, false, false], ['c', NAME + '×', true, false]]);
  assert.equal(await evaluate("srfViz.host.addView({ id: 'a', title: 'again' }) === a && a.title"), 'A');
  await evaluate("b.tab.click(); b.tab.click(); c.activate(); b.close(); a.tab.querySelector('.view-tab-close').click()");  // a plugin that listens to its tab comes after the page; × is no click on the tab
  assert.deepEqual(await evaluate('[heard, tabs()]'), [['a+', 'a-', 'b+', 'plugin true', 'plugin true'], [['a', 'A×', true, false], ['b', NAME, false, true], ['c', NAME + '×', true, false]]]);
  await evaluate("a.open(false); heard = []; strip.querySelector('.view-add').click()");
  assert.deepEqual(await evaluate("[menu(), document.activeElement.textContent]"), [[[NAME], 'true'], NAME]);
  await evaluate("document.querySelector('.view-add-menu button').click()");
  assert.deepEqual(await evaluate('[heard, menu(), tabs().map((tab) => tab.slice(2))]'), [['b-', 'c+'], [null, 'false'], [[false, false], [false, false], [false, true]]]);
  await evaluate("strip.querySelector('.view-add').click()");
  assert.deepEqual(await evaluate('menu()'), [['All views are open'], 'true']);
  await evaluate("strip.querySelector('.view-add').click()");
  await evaluate("heard = []; c.close()");  // the first one that is open is looked at
  assert.deepEqual(await evaluate("[heard, document.querySelector('.view-panel.active') === srfViz.host.view('map').panel]"), [['c-'], true]);
  for (const away of ["strip.querySelector('.view-add').click()", "document.dispatchEvent(new KeyboardEvent('keydown', { key: 'Escape' }))", "a.tab.dispatchEvent(new PointerEvent('pointerdown', { bubbles: true }))"]) {
    await evaluate("strip.querySelector('.view-add').click()");
    assert.ok((await evaluate('menu()'))[0]);
    await evaluate(away);
    assert.deepEqual(await evaluate('menu()'), [null, 'false'], away);
  }
  await evaluate("globalThis.kept = b.tab; b.setTitle('B'); for (const id of 'ac') srfViz.host.removeView(id)");  // gone, renamed (the same button)
  assert.deepEqual(await evaluate("[tabs(), b.tab === kept, a.tab.isConnected, a.panel.isConnected]"), [[['b', 'B', false, false]], true, false, false]);
  // 2D and 3D: a scene in every view that shows one
  await evaluate("srfViz.host.view('3d').activate()");
  const scenes = "['srf-viz-map-scene', 'srf-viz-orbit-scene'].map((one) => srfViz.host.views().filter((view) => view.panel.querySelector(one)).map((view) => view.id).join())";
  assert.deepEqual(await evaluate(scenes), ['map', '3d']);
  await evaluate("globalThis.other = srfViz.host.addSceneView({ mode: '3d' }); other.activate()");
  assert.deepEqual(await evaluate(scenes), ['map', '3d,3d@*']);
  await evaluate("srfViz.host.view('3d').activate()");
  // the line under a scene: the hint and the controls of 3D do not lie on each other, whatever the width
  await evaluate("globalThis.wide = document.createElement('span'); wide.style.width = '420px'; srfViz.host.addSceneControl(wide, '3d')");
  for (const width of [1500, 1100, 390]) {
    await page.send('Emulation.setDeviceMetricsOverride', { width, height: 800, deviceScaleFactor: 1, mobile: false });
    await sleep(200);
    assert.deepEqual(await evaluate("(([a, b, body]) => [a.width > 0 && b.width > 0, a.right <= b.left || a.bottom <= b.top, b.bottom <= body.bottom && b.right <= body.right])(['#hint', '#scene-controls', '#view-body'].map((one) => document.querySelector(one).getBoundingClientRect()))"), [true, true, true], `hint and controls, ${width} px`);
  }
  await page.send('Emulation.clearDeviceMetricsOverride');
  await evaluate("wide.remove(); srfViz.host.view('map').activate()");
  assert.equal(await evaluate("document.querySelector('#scene-controls').checkVisibility()"), false, 'the controls of 3D are not there in 2D');
  await evaluate("srfViz.host.view('3d').activate()");
  // Fit is there in 3D too: the 2D view that is not seen keeps its size, it fits when it is looked at again
  await evaluate("globalThis.unfit = srfViz.host.addOverlay({ bounds: () => ({ minX: 0, minY: 0, maxX: 10, maxY: 10 }) }); document.querySelector('#fit').click(); unfit()");
  const [fitted, ...middle] = (await evaluate("new URLSearchParams(location.search).get('cam2')")).split(',').map(Number);
  assert.deepEqual([fitted > 10 && fitted < 100 && fitted !== 60, middle], [true, [5, 5]]);
  await evaluate("srfViz.host.removeView('3d@*'); srfViz.host.removeView('b')");
  // and in the page itself: closed and opened again, kept in the address, and the last one stays
  await evaluate("globalThis.one = srfViz.host.addView({ id: 'one', title: 'One' }); globalThis.two = srfViz.host.addView({ id: 'two', title: 'Two' }); two.tab.click()");
  const shown = "[one.tab.hidden, two.tab.hidden, two.tab.classList.contains('active'), two.panel.classList.contains('active'), location.search.includes('views=-two')]";
  await sleep(500);
  assert.deepEqual(await evaluate(shown), [false, false, true, true, false]);
  await evaluate("two.tab.querySelector('.view-tab-close').click()");
  await sleep(500);
  assert.deepEqual(await evaluate(shown), [false, true, false, false, true]);
  await evaluate("document.querySelector('#view-tabs .view-add').click(); [...document.querySelectorAll('.view-add-menu button')].find((item) => item.textContent === 'Two').click()");
  await sleep(500);
  assert.deepEqual(await evaluate(shown), [false, false, true, true, false]);
  await evaluate("for (const view of srfViz.host.views()) view.close()");
  assert.equal(await evaluate('srfViz.host.views().filter((view) => !view.closed).length'), 1);
  await evaluate("one.setTitle('Uno'); srfViz.host.removeView('two')");
  assert.deepEqual(await evaluate("[one.tab.firstChild.textContent, document.querySelector('#view-tabs [data-view=two]'), two.panel.isConnected]"), ['Uno', null, false]);

  // <srf-viz-view-tools>: the buttons of the view that is looked at
  await evaluate(`(() => {
    const { host } = srfViz;
    globalThis.line = document.querySelector('#view-tools');
    globalThis.tools = () => [line.classList.contains('has-tools'), [...line.children].filter((group) => !group.hidden).flatMap((group) => [...group.children].map((one) => [seen(one).trim(), one.classList.contains('active')]))];
    host.addView({ id: 'plain', title: 'Plain' });
    host.addOverlay({ key: 'odd', label: 'odd', tool: ${JSON.stringify(NAME)}, visible: false });
    host.addOverlay({ key: 'odd', label: 'odd', tool: 'again' });
    host.addView({ id: 'own', title: 'Own', tools: [{ key: 'odd', label: 'Mine' }] });
    host.view('map').open();
  })()`);
  const scene = (odd) => [true, [['Fit', false], ['follow (F)', false], ['Grid', true], [NAME, odd]]];
  assert.deepEqual(await evaluate('tools()'), scene(false));
  await evaluate("line.querySelector('[data-setting=odd]').click()");
  assert.deepEqual(await evaluate('tools()'), scene(true));
  await evaluate("srfViz.host.view('own').activate()");
  assert.deepEqual(await evaluate('tools()'), [true, [['Mine', true]]]);
  await evaluate("srfViz.host.view('plain').activate()");
  assert.deepEqual(await evaluate('tools()'), [false, []]);
  await evaluate("srfViz.host.removeView('own'); srfViz.host.removeView('plain')");

  // <srf-viz-topic-picker>
  await evaluate(`(() => {
    globalThis.asked = [];
    globalThis.heard = {};
    const end = (topic, type, publisher = true) => ({ topic, type, publisher });
    const says = { 'a#1': { endpoints: [end('imu/data', 'Imu'), end('phone/imu', 'Imu'), end('phone/imu', 'Imu'), end('other/imu', 'Imu', false), end('scan', 'Scan'), end(${JSON.stringify(NAME)}, 'Imu')] }, 'b#2': { endpoints: [] } };
    globalThis.at = 'a#1';
    globalThis.fakeHost = {
      router: srfViz.host.router,
      reference: () => at, references: { subscribe: (callback) => { globalThis.look = (origin) => callback(at = origin); } }, apps: () => Object.keys(says).map((origin) => ({ origin })), topicInfo: () => undefined, toast: (text) => asked.push(['toast', text]),
      subscribe: (name, callback) => { heard[name] = callback; return () => delete heard[name]; },
      registerTopic: async ({ name, subscribe }) => { asked.push([subscribe === false ? 'off' : 'on', name]); },
      callService: async (method, params) => { if (method === 'app/info') { if (!says[params.app]) throw new Error('silent'); return says[params.app]; } asked.push([method, params.name]); },
    };
    globalThis.picker = document.createElement('srf-viz-topic-picker');
    globalThis.names = () => [...picker.querySelectorAll('option')].map((one) => one.textContent);
    globalThis.missing = () => picker.querySelector('.warn').checkVisibility();
    globalThis.picked = () => [picker.topic, picker.available, picker.querySelector('select').value, missing(), Object.keys(heard)];
    globalThis.choose = (name) => { const list = picker.querySelector('select'); list.value = name; list.dispatchEvent(new Event('change', { bubbles: true })); };
    picker.start(fakeHost, { label: ${JSON.stringify(NAME)}, type: 'Imu', kind: 5, topic: 'imu/data', key: 'test', onMessage: () => {}, onChange: (name) => asked.push(['changed', name]) });
    document.body.append(picker);
  })()`);
  await sleep(300);
  assert.deepEqual(await evaluate("[picker.querySelector('label').textContent, names(), picked(), asked]"), [NAME, [NAME, 'imu/data (default)', 'phone/imu', 'Type a name…'], ['imu/data', true, 'imu/data', false, ['imu/data']], [['on', 'imu/data']]]);
  await evaluate("asked = []; choose('phone/imu')");
  await sleep(600);
  assert.deepEqual(await evaluate("[picked(), asked, new URLSearchParams(location.search).get('topic.test')]"), [['phone/imu', true, 'phone/imu', false, ['phone/imu']], [['changed', 'phone/imu'], ['off', 'imu/data'], ['topic/unsubscribe', 'imu/data'], ['on', 'phone/imu']], 'phone/imu']);
  await evaluate("asked = []; window.prompt = () => ' typed/imu '; choose('')");  // a name that nobody publishes: it says so
  await evaluate('picker.ready()');
  assert.deepEqual(await evaluate("[names(), picked()]"), [[NAME, 'imu/data (default)', 'phone/imu', 'typed/imu', 'Type a name…'], ['typed/imu', false, 'typed/imu', true, ['typed/imu']]]);
  await evaluate("window.prompt = () => null; choose(''); picker.listen(false); picker.ready()");  // cancelled, then no messages
  assert.deepEqual(await evaluate('picked()'), ['typed/imu', false, 'typed/imu', true, []]);
  await evaluate("picker.listen(true); picker.choose(''); look('c#3')");  // back to the default, and an App that does not answer: not known
  await sleep(600);
  assert.deepEqual(await evaluate("[names(), picked(), location.search.includes('topic.test')]"), [['imu/data (default)', 'Type a name…'], ['imu/data', null, 'imu/data', false, ['imu/data']], false]);
  await evaluate("look('b#2')");
  await sleep(200);
  assert.deepEqual(await evaluate('picked()'), ['imu/data', false, 'imu/data', true, ['imu/data']]);
  await evaluate("picker.remove(); look('a#1')");  // also while it is not in the page: a panel that was not opened yet
  await sleep(200);
  assert.equal(await evaluate('picker.available'), true);

  // <srf-viz-toast>
  await evaluate("globalThis.said = document.body.appendChild(document.createElement('srf-viz-toast')); 0");
  await sleep(100);
  await evaluate("srfViz.host.toast('first', 100, false); srfViz.host.toast(" + JSON.stringify(NAME) + ", 600, true)");
  await sleep(300);  // the time of the first one is over, the second one stays
  assert.deepEqual(await evaluate('[said.textContent, said.firstChild.className]'), [NAME, 'toast show ok']);
  await sleep(500);
  assert.equal(await evaluate('said.firstChild.className'), 'toast ok');
  await evaluate("srfViz.host.toast('from a plugin')");
  assert.deepEqual(await evaluate("[document.querySelector('#toast').textContent, document.querySelector('#toast .toast').className]"), ['from a plugin', 'toast show']);

  // <srf-viz-time-chart>, <srf-viz-attitude>
  await evaluate(`(() => {
    globalThis.holder = document.createElement('div');
    holder.style.cssText = 'position:fixed;top:0;left:0;width:500px;height:300px;display:flex;z-index:9';
    document.body.append(holder);
    globalThis.chart = document.createElement('srf-viz-time-chart');
    holder.append(chart);
    globalThis.phone = document.createElement('srf-viz-attitude');
    phone.style.cssText = 'flex:none;width:150px';
    holder.append(phone);
    document.body.append(chart.controls);
    globalThis.cell = chart.cell({ title: ${JSON.stringify(NAME)}, unit: 'm', lines: [{ name: 'x', color: '#ff0000' }] });
    globalThis.rare = chart.cell({ title: 'rare', optional: true, lines: [{ name: '' }] });
    globalThis.red = () => { const canvas = chart.querySelector('canvas'), { data } = canvas.getContext('2d').getImageData(0, 0, canvas.width, canvas.height); let count = 0; for (let i = 0; i < data.length; i += 4) if (data[i] > 200 && data[i + 1] < 60) ++count; return count; };
    for (let i = 0; i < 100; ++i) cell.push(1000 + i / 100, [Math.sin(i / 10)]);
    chart.notice(${JSON.stringify(NAME)});
    phone.set({ x: 0, y: 0, z: 0, w: 1 });
  })()`);
  await sleep(300);
  assert.deepEqual(await evaluate("[red() > 20, chart.querySelector('b').textContent, [...chart.querySelectorAll('.tc-cell')].map((node) => node.hidden), chart.querySelector('.title').textContent, chart.querySelector('.tc-notice').textContent]"), [true, Math.sin(9.9).toFixed(2), [false, true], NAME, NAME]);
  assert.deepEqual(await evaluate("[[...chart.controls.children].map(seen), [...chart.querySelectorAll('.tc-marks > div')].map(seen).slice(-2)]"), [['10 s', '30 s', '60 s', 'Pause'], ['-6 s', 'now']]);
  await evaluate("chart.controls.children[0].click(); chart.controls.children[3].click()");
  assert.deepEqual(await evaluate("[[...chart.controls.children].map((node) => node.getAttribute('aria-pressed')), seen(chart.controls.children[3]), [...chart.querySelectorAll('.tc-marks > div')].map(seen).slice(-2)]"), [['true', 'false', 'false', 'true'], 'Resume', ['-2 s', 'paused']]);
  await evaluate("chart.notice(''); chart.dispatchEvent(new KeyboardEvent('keydown', { key: 'ArrowLeft' })); chart.controls.children[3].click(); rare.push(1001, [1])");
  await sleep(200);
  assert.deepEqual(await evaluate("[seen(chart.querySelector('.here')), chart.querySelector('.here').hidden, chart.querySelector('.tc-notice').checkVisibility(), chart.querySelectorAll('.tc-cell')[1].hidden]"), ['-0.1 s', false, false, false]);
  await evaluate('chart.clear()');
  await sleep(200);
  assert.deepEqual(await evaluate("[red(), phone.querySelector('canvas').getAttribute('aria-label'), new Set(phone.querySelector('canvas').getContext('2d').getImageData(0, 0, phone.clientWidth, phone.clientHeight).data).size > 20]"), [0, 'Attitude of the device', true]);
  await evaluate('chart.controls.remove(); holder.remove()');

  // <srf-viz-diagnostics>
  await evaluate(`(() => {
    globalThis.view = document.createElement('srf-viz-diagnostics');
    globalThis.shownApps = [
      { origin: 'pak#1', label: 'pak', level: 1, aggregated: true, items: [
        { status: { name: '/Sensors', level: 1 }, label: 'Sensors', depth: 0 },
        { status: { name: '/Sensors/lidar', level: 2, message: ${JSON.stringify(NAME)}, hardware_id: 'usb0', values: [{ key: 'rate', value: '0' }] }, label: 'lidar', depth: 1 }] },
      { origin: '', label: '', aggregated: false, items: [{ status: { name: 'viz', level: 3 }, label: 'viz', depth: 0 }] },
    ];
    document.body.append(view);
    view.show(shownApps);
  })()`);
  await sleep(300);
  const lines = "[...view.querySelectorAll('.diag-summary, .muted, summary, .msg, .kv')].map(seen)";
  const said = ['pak: WARN (agg) · Overall: no state (collected here)', 'pak', 'Sensors [WARN]', '-', 'lidar [ERROR]', NAME, 'hardware_id: usb0', 'rate = 0', 'viz [STALE]', '-'];
  assert.deepEqual(await evaluate(lines), said);
  assert.equal(await evaluate("view.querySelector('.diag-summary').style.color"), 'var(--warn)');
  await evaluate("view.querySelectorAll('summary')[1].click()");
  await sleep(200);
  await evaluate('view.show(shownApps)');  // drawn again every second: what was unfolded stays so
  assert.deepEqual(await evaluate("[...view.querySelectorAll('details')].map((node) => node.open)"), [false, true, false]);
  assert.deepEqual(await evaluate(lines), said);
  await evaluate('view.show([])');
  assert.deepEqual(await evaluate(lines), ['No diagnostics', 'No diagnostics']);

  assert.equal(await evaluate('globalThis.ran ?? 0'), 0, 'a name ran as a program');
  assert.deepEqual(page.troubles, []);
  await evaluate("(() => { try { new Function('1')(); } catch { /* swallowed, like in SWC */ } })()");  // the list above would have told
  await sleep(200);
  assert.ok(page.troubles.some((text) => text.includes('the script policy stopped eval')), 'nobody watches for eval');
  console.log('parts: topic window, topic list, view tabs, view tools, toast, time chart, attitude, diagnostics, device status');
} finally { await page.close(); await server.stop(); }
