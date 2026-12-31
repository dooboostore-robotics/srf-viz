// What a plugin (plain js in another repository) may rely on: the names of the host object, that adding a panel gives its element at once,
// what it tells (the reference, the targets, a lost connection) and the classes of style.css. Runs in a real Chrome on a real gateway: node test_host.mjs <srf_viz_web>
// A name was added on purpose: node test_host.mjs <srf_viz_web> --write
import assert from 'node:assert/strict';
import { readFileSync, writeFileSync } from 'node:fs';
import { hasChrome, open, sleep } from './browser.mjs';
import { gateway } from './gateway.mjs';

if (!hasChrome()) { console.log('skipped: no Chrome'); process.exit(77); }
const NAMES = new URL('./host_names.json', import.meta.url), WWW = new URL('../../artifacts/web', import.meta.url).pathname;

// The probe is an ordinary plugin that makes its panel by itself
const PROBE = `
import { say, t } from '../i18n.js';
export default { probe: (host) => {
  const seen = globalThis.probe = { events: [], host };
  const all = (object) => { const list = []; for (const key in object) list.push(key); return list; };  // the inherited ones too
  const names = (object, front = '') => all(object).flatMap((key) => [front + key, ...(key === 'draw' ? names(object[key], 'draw.') : [])]);
  seen.names = names(host).sort();
  seen.router = host.router === document.querySelector('#app').router;
  for (const name of ['references', 'targetChanges', 'cleared']) host[name].subscribe((value) => seen.events.push([name, value ?? null]));

  const body = host.addPanel('Probe panel');
  seen.panel = body instanceof HTMLElement && body.isConnected && body.className === 'body' && body.parentElement.matches('section.panel') && body.closest('.plugin-view') !== null;
  const value = host.addRow(body, 'left', 'right');
  seen.row = value instanceof HTMLElement && value.className === 'value' && value.textContent === 'right' && value.parentElement.matches('.field') && value.parentElement.parentElement === body;
  const view = host.addView({ id: 'probe', title: 'Probe' });
  seen.view = view.panel instanceof HTMLElement && view.panel.isConnected && view.panel.className === 'view-panel' && host.view('probe') === view;
  const grid = t('srf-viz.common.grid');
  seen.said = say(say(body.appendChild(document.createElement('p')), t((tr) => tr(grid) + ' <b>')), grid, 'title');
  seen.option = say(body.appendChild(document.createElement('select')).appendChild(new Option()), grid);
  host.app.observeMessage('viz:lang-changed').subscribe(({ data }) => { seen.heard = data; });
  seen.reference = () => host.reference();
  seen.active = () => view.panel.classList.contains('active');

  // the look that plugins take from style.css: the class changes the element
  const look = (tag, name, property, inside = '') => {
    const make = (className) => { const node = document.createElement(tag); node.className = className; body.append(node); const at = inside ? node.appendChild(document.createElement(inside)) : node; const value = getComputedStyle(at)[property]; node.remove(); return value; };
    return make(name) !== make(name.split(' ').slice(0, -1).join(' '));
  };
  seen.looks = { bad: look('span', 'value bad', 'color'), warn: look('span', 'value warn', 'color'), primary: look('button', 'primary', 'backgroundColor'), field: look('div', 'field', 'display') };
  return {};
} };`;

// and this is what a library ships: one file with a function for each of its panels
const LIBRARY = `
import { elementDefine, onConnectedBody } from '/swc.js';
let calls = 0;
export default {
  probe_a(host, entry) { globalThis.hostA = host; return { api: [entry.name, ++calls] }; },
  probe_b(host, entry) {
    class Probe extends HTMLElement { render() { return '<b>made</b>'; } }
    onConnectedBody(Probe.prototype, 'render', Object.getOwnPropertyDescriptor(Probe.prototype, 'render'));
    elementDefine('probe-element', { window })(Probe);
    const element = host.addPanel('B').appendChild(document.createElement('probe-element'));
    return { api: [entry.name, ++calls, element] };
  },
};`;

// HTML in which text of others got in: shown, but nothing of it runs
const HTML = '<b class="x" title="kept" OnClick="ran()">text</b><script>ran()</' + 'script><img src="x" onerror="ran()"><iframe srcdoc="x"></iframe><a href=" java\tscript:ran()"></a><a href="https://example.com/"></a><svg><a><set attributeName="href" to="javascript:ran()"/></a><g onload="ran()"></g></svg><template><img onerror="ran()"></template>';
const SAFE = '<b class="x" title="kept">text</b><img src="x"><a></a><a href="https://example.com/"></a><svg><a></a><g></g></svg><template><img></template>';

// a definition: what it gives is made when its tab is opened, and it hears when it is shown and left
const LIFE = `
export default {
  life: (host, entry) => {
    const heard = globalThis.life = [];
    const screen = (name, element) => ({ title: name, factory: () => { heard.push(name + ' made'); return element; },
      connected: (given, element) => { globalThis.lifeOf = { ...globalThis.lifeOf, [name]: element.innerHTML }; heard.push([name, 'on', element.textContent, element.checkVisibility(), given === host].join(' ')); }, disconnected: (given, element) => heard.push(name + ' off ' + element.textContent) });
    const paragraph = (text) => Object.assign(host.window.document.createElement('p'), { textContent: text });
    return { main: screen('main', ${JSON.stringify(HTML)}), menu: [screen('one', paragraph('node')), { ...screen('two'), factory: () => { throw new Error('two is broken'); } }], api: { of: entry.name }, placed: () => heard.push('placed ' + Boolean(host.view('life'))) };
  },
};`;

const server = await gateway(process.argv[2], { www: WWW });
let page;
try {
  const manifest = await (await fetch(server.url + 'plugins.json')).json();
  page = await open(server.url + '?debug', { files: { '/plugins.json': JSON.stringify([...manifest, ...['probe_a', 'probe_b', 'probe_c'].map((name) => ({ name, title: name, module: '/probe_library.js' })), { name: 'probe_d', module: '/probe_other.js' }, { name: 'life', title: 'Life', module: '/probe_life.js' }, { name: 'probe', title: 'Probe', module: '/plugins/probe_test.js' }]), '/plugins/probe_test.js': PROBE, '/probe_library.js': LIBRARY, '/probe_other.js': 'export function init() {}', '/probe_life.js': LIFE } });
  for (let i = 0; i < 100 && !await page.evaluate('Boolean(globalThis.probe && globalThis.srfViz?.host.plugin("probe"))'); ++i) await sleep(100);
  const { names, router, panel, row, view, looks } = await page.evaluate('(({ active, reference, said, option, host, ...rest }) => rest)(probe)');

  if (process.argv.includes('--write')) writeFileSync(NAMES, JSON.stringify(names, null, 1) + '\n');
  assert.deepEqual(JSON.parse(readFileSync(NAMES, 'utf8')).filter((name) => !names.includes(name)), [], 'names that went away from the host object');
  assert.ok(router, 'host.router is the router of the page');
  assert.ok(panel && row && view, 'addPanel, addRow and addView give their element at once, in the page');
  assert.deepEqual(looks, { bad: true, warn: true, primary: true, field: true }, 'classes of style.css');

  assert.deepEqual(await page.evaluate("(({ plugin }) => [plugin('probe_a').api, plugin('probe_b').api.slice(0, 2), plugin('probe_b').api[2].textContent, plugin('probe_a').tab])(srfViz.host)"), [['probe_a', 1], ['probe_b', 2], 'made', null], 'a library: the function of its id, one module for both');
  const [missing, other, ...others] = page.troubles.splice(0);
  assert.ok(missing.includes('plugin probe_c') && missing.includes('/probe_library.js has no default.probe_c') && other?.includes('/probe_other.js has no default.probe_d') && !others.length, 'a file without the plugin says so: ' + [missing, other, ...others]);
  assert.ok(await page.evaluate("document.querySelector('srf-viz-toast').textContent.includes('has no default.probe_d')"), 'also on the screen');

  // its life: placed at the start, made when its tab is opened first, on and off each time
  const life = () => page.evaluate('life.splice(0)');
  assert.deepEqual([await life(), await page.evaluate("srfViz.host.plugin('life').api")], [['placed true'], { of: 'life' }]);
  const open_ = (what) => page.evaluate(`srfViz.host.${what}.activate(); 0`);
  await open_("view('life')");
  await open_("view('life')");
  assert.deepEqual(await life(), ['main made', 'main on text true true']);
  assert.equal(await page.evaluate('lifeOf.main'), SAFE, 'HTML of a plugin: what would run is taken out');
  await open_("view('map')");
  await open_("view('life')");
  assert.deepEqual(await life(), ['main off text', 'main on text true true']);
  await page.evaluate("srfViz.host.view('life').close(); 0");
  assert.deepEqual(await life(), ['main off text']);
  await open_("plugin('life')");
  assert.deepEqual(await life(), ['one made', 'one on node true true']);
  assert.ok(page.troubles.splice(0).join().includes('two is broken'), 'a screen that cannot be made says so, the others stay');
  await open_("plugin('diagnostics')");
  assert.deepEqual(await life(), ['one off node']);

  // after init too, what a plugin does is its own: its name on the topics, its tab for the panels. No tab (probe_a): under all of them
  assert.deepEqual(await page.evaluate(`(async () => {
    const { hostA } = globalThis, info = (name) => (({ source, qos, subscribed }) => [source, qos, subscribed])(hostA.topicInfo(name));
    await hostA.registerTopic({ name: 'late', kind: 2, qos: 'latched', subscribe: false });
    const registered = info('late');
    probe.host.subscribe('late', () => {});  // a topic that is switched off keeps its qos
    for (let i = 0; i < 50 && info('late')[0] === registered[0]; ++i) await new Promise((ok) => setTimeout(ok, 100));
    const tab = (body) => body.closest('.plugin-view') === hostA.plugin('probe').panel;
    return [registered, info('late'), tab(probe.host.addPanel('late')), hostA.addPanel('late').closest('section').parentElement.id];
  })()`), [['probe_a', 'latched', false], ['Probe', 'latched', false], true, 'control-panel-panels']);
  // heard before the page knows the topic: the name is put on it when it comes
  assert.equal(await page.evaluate(`(async () => {
    const { host } = probe;
    host.subscribe('later', () => {});
    await host.callService('topic/register', { name: 'later', kind: 2, source: 'project', subscribe: false });
    await host.refreshTopics();
    for (let i = 0; i < 50 && host.topicInfo('later').source === 'project'; ++i) await new Promise((ok) => setTimeout(ok, 100));
    return host.topicInfo('later').source;
  })()`), 'Probe');
  await page.evaluate("document.querySelectorAll('#control-panel-panels > section').forEach((late) => late.remove())");

  await page.evaluate('srfViz.host.view("probe").activate()');
  assert.equal(await page.evaluate('probe.active()'), true, 'the view that is shown has the class active');

  await page.evaluate('probe.events.length = 0; srfViz.host.setReference("probe_b#2222")');
  assert.deepEqual(await page.evaluate('probe.events'), [['references', 'probe_b#2222'], ['targetChanges', null]]);

  // a press that the browser breaks off: the tool drops it, and hears no release of a later one
  assert.deepEqual(await page.evaluate(`(() => {
    const { host } = srfViz, heard = [], tell = (what) => () => { heard.push(what); };
    let on = true;
    host.view('map').activate();
    const remove = host.addMapTool({ active: () => on, down: tell('down'), move() {}, up: tell('up'), cancel: tell('cancel') });
    const canvas = [...document.querySelectorAll('.view-panel.active canvas')].find((one) => one.checkVisibility());
    const send = (type, more) => canvas.dispatchEvent(new PointerEvent(type, { bubbles: true, cancelable: true, pointerId: 1, button: 0, clientX: 400, clientY: 400, ...more }));
    send('pointerdown'); send('pointercancel');
    on = false;
    send('pointerdown'); send('pointerup');
    // so does a second finger, and then no finger that leaves is a release: a goal would go
    on = true;
    heard.push('two');
    send('pointerdown'); send('pointerdown', { pointerId: 2, clientX: 500 }); send('pointerup', { pointerId: 2 }); send('pointermove'); send('pointerup');
    // not for the tool: another button, and a press that somebody asked for
    heard.push('other');
    send('pointerdown', { button: 2 }); send('pointerup', { button: 2 });
    host.captureMapClick(tell('click')); send('pointerdown'); send('pointerup'); host.captureMapClick(null);
    heard.push('again');
    send('pointerdown'); send('pointerup');
    remove();
    send('pointerdown'); send('pointerup');
    return heard;
  })()`), ['down', 'cancel', 'two', 'down', 'cancel', 'other', 'click', 'again', 'down', 'up']);
  // a press that is held while its view goes away, or the window: the tool drops it, and the release does nothing. The next press is a press again
  const twin = await page.evaluate("srfViz.host.addSceneView({ mode: 'map' }).id");
  for (const [mode, add] of [['map', 'addMapTool'], ['3d', 'add3dTool']]) assert.deepEqual(await page.evaluate(`(() => {
    const { host } = srfViz, heard = [], tell = (what) => () => { heard.push(what); return true; }, mode = '${mode}';
    host.view(mode).activate();
    const remove = host.${add}({ active: () => true, down: tell('down'), move: tell('move'), up: tell('up'), cancel: tell('cancel') });
    const canvasOf = (id) => host.view(id).panel.querySelector('canvas'), canvas = canvasOf(mode);
    const send = (type, more, to = canvas) => to.dispatchEvent(new PointerEvent(type, { bubbles: true, cancelable: true, pointerId: 1, button: 0, clientX: 400, clientY: 400, ...more }));
    for (const away of ['probe', mode === 'map' ? '3d' : 'map']) { send('pointerdown'); host.view(away).activate(); send('pointermove'); send('pointerup'); host.view(mode).activate(); }
    heard.push('blur');
    send('pointerdown'); window.dispatchEvent(new Event('blur')); send('pointermove'); send('pointerup');
    heard.push('finger');  // the release of a finger that was given up is not the one of the next finger
    send('pointerdown'); window.dispatchEvent(new Event('blur')); send('pointerdown', { pointerId: 2 }); send('pointerup'); send('pointerup', { pointerId: 2 });
    heard.push('hidden');
    send('pointerdown'); document.dispatchEvent(new Event('visibilitychange')); send('pointerup');
    heard.push('lost');  // a release that never came: the next press is a new one
    send('pointerdown'); send('pointerdown'); send('pointerup');
    if (mode === 'map') {
      heard.push('two');  // a second 2D view does not get the tool while it is held
      const second = canvasOf('${twin}');
      send('pointerdown'); send('pointerdown', { pointerId: 2 }, second); send('pointerup', { pointerId: 2 }, second); send('pointerup');
      send('pointerdown', {}, second); send('pointerup', {}, second);
    }
    remove();
    return heard;
  })()`), ['down', 'cancel', 'down', 'cancel', 'blur', 'down', 'cancel', 'finger', 'down', 'cancel', 'down', 'up', 'hidden', 'down', 'cancel', 'lost', 'down', 'cancel', 'down', 'up', ...(mode === 'map' ? ['two', 'down', 'up', 'down', 'up'] : [])], `held, ${mode}`);
  await page.evaluate(`srfViz.host.removeView('${twin}'); 0`);
  assert.deepEqual(page.troubles, [], 'errors in the console');  // the script policy too
  // splats3d.js sorts in a Worker made from text
  assert.equal(await page.evaluate("new Promise((ok) => { const made = new Worker(URL.createObjectURL(new Blob(['postMessage(7)'], { type: 'text/javascript' }))); made.onmessage = ({ data }) => ok(data); made.onerror = () => ok('blocked'); })"), 7);
  // text from outside that ends up as HTML does not run
  await page.evaluate('document.body.insertAdjacentHTML("beforeend", "<img src=x onerror=globalThis.ran=1>")');
  await sleep(500);
  assert.equal(await page.evaluate('globalThis.ran ?? 0'), 0, 'the script policy is on');

  // the address: secrets do not stay in it, what is chosen does, and the bare address opens what was shown last
  const go = async (address) => { await page.evaluate(`globalThis.leaving = true; location.href = ${JSON.stringify(address)}; 0`); for (let i = 0; i < 100 && !await page.evaluate("Boolean(!globalThis.leaving && globalThis.probe && globalThis.probe.names && document.querySelector('.view-tab.active'))").catch(() => false); ++i) await sleep(100); await sleep(700); };
  // a slow network (a phone): the page waits for its elements however long the texts take
  await page.send('Network.emulateNetworkConditions', { offline: false, latency: 150, downloadThroughput: -1, uploadThroughput: -1 });
  await go('/?debug&lang=en&view=probe');
  assert.equal(await page.evaluate("document.querySelector('.view-tab.active')?.dataset.view"), 'probe', 'the page starts on a slow network');
  await page.send('Network.emulateNetworkConditions', { offline: false, latency: 0, downloadThroughput: -1, uploadThroughput: -1 });
  const params = (name) => page.evaluate(`new URLSearchParams(location.search).getAll(${JSON.stringify(name)})`);
  await go('/?token=abc&PIN=1&lang=ko&view=probe&displays=-grid&off.pak=scan&off.pak=map');
  assert.deepEqual([await params('token'), await params('PIN'), await params('lang'), await params('view'), await params('displays'), await params('off.pak')], [[], [], ['ko'], ['probe'], ['-grid'], ['scan', 'map']]);
  assert.deepEqual(await page.evaluate("[document.documentElement.lang, document.querySelector('.view-tool[data-setting=grid]').classList.contains('active'), document.querySelector('.view-tab.active').dataset.view]"), ['ko', false, 'probe']);
  await page.evaluate("globalThis.kept = document.querySelector('srf-viz-viewer-page'); document.querySelector('.view-tool[data-setting=grid]').click()");
  assert.deepEqual([await params('displays'), await page.evaluate("kept === document.querySelector('srf-viz-viewer-page')")], [[], true]);
  assert.ok(!(await page.evaluate("localStorage.getItem('srf.view')")).includes('abc'));
  await go('/');
  assert.deepEqual([await params('lang'), await params('view'), await params('off.pak')], [['ko'], ['probe'], ['scan', 'map']]);
  // … and so do the switches that are drawn before anything else is there
  await page.evaluate("document.querySelector('.view-tool[data-setting=grid]').click(); document.querySelector('#follow').click()");
  const switches = "[document.querySelector('.view-tool[data-setting=grid]').classList.contains('active'), document.querySelector('#follow').checked]";
  assert.deepEqual([await page.evaluate(switches), await params('displays'), await params('follow')], [[false, false], ['-grid'], ['0']]);
  await go('/');
  assert.deepEqual([await page.evaluate(switches), await params('displays'), await params('follow')], [[false, false], ['-grid'], ['0']]);
// another language: at once, the page is not loaded again. Texts, a title and an option of a plugin, and the message for the rest
  const seen = () => page.evaluate("[[...probe.said.children].filter((one) => getComputedStyle(one).display !== 'none').map((one) => one.textContent).join('|'), probe.said.title, probe.option.textContent, probe.heard]");
  const language = (to) => page.evaluate(`globalThis.same = true; { const list = document.querySelector('#language'); list.value = '${to}'; list.dispatchEvent(new Event('change', { bubbles: true })); }`);
  await language('en');
  await sleep(300);
  assert.deepEqual(await seen(), ['Grid <b>', 'Grid', 'Grid', 'en']);
  await language('ko');
  await sleep(300);
  assert.deepEqual(await seen(), ['격자 <b>', '격자', '격자', 'ko']);
  await language('en');
  await sleep(300);
  assert.equal(await page.evaluate("globalThis.same && document.documentElement.lang"), 'en');

  // the page chooses its first ★ up to a second after it is loaded: that is not an event of the lost connection
  for (let i = 0; i < 100 && !await page.evaluate('probe.reference()'); ++i) await sleep(100);
  await page.evaluate('probe.events.length = 0');
  await server.stop();
  for (let i = 0; i < 30 && !await page.evaluate('probe.events.length'); ++i) await sleep(100);
  assert.equal((await page.evaluate('probe.events'))[0]?.[0], 'cleared');
  console.log(`host: ${names.length} names, panel, row, view, events, classes, script policy`);
} finally { await page?.close(); await server.stop(); }
