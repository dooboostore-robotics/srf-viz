// Everything that the web viewer says and offers, as sorted lines: make it before and after a change of the page and compare.
//   SRF=<srf> node inventory.mjs <a viz-web program> <recording.mcap> > before.txt      about 3 minutes: English and Korean, wide and phone, twice each
//   node inventory.mjs --compare before.txt after.txt                                   exit 1 when a line is gone
// The recording is played paused, so every run sees the same. Numbers and App ids are masked. A line that only one of the two runs saw starts with ~ and is
// never missed. shortcut: a line that is there twice in one view counts once, count them when a view repeats its buttons. What is drawn in a canvas (the map, charts) is not in here: look at pictures for that. A rate that is '-' in one run and a number in the other is no loss.
import { readFileSync } from 'node:fs';
import { pathToFileURL } from 'node:url';
import { open, sleep } from './browser.mjs';
import { gateway, PLAYING, replay } from './gateway.mjs';

// runs in the page: the visible elements that say or offer something, also inside shadow roots
const COLLECT = `((scope, root = 'body') => {
  const lines = [], mask = (text) => text.replace(/#[0-9a-f]{4,}…?/g, '#id').replace(/[-+]?\\d+(\\.\\d+)?(?!\\.?\\d|D\\b)/g, '0').replace(/\\b0[KMG]?B?\\/s/g, '0/s').replace(/(dropped|버림) 0 · 0ms · (received|받음) 0 · | · (age|나이) 0 ms/g, '').replace(/ \\(app [^)]*\\)/g, '').replace(/just now|0 s ago|방금|0초 전/g, 'some time ago').replace(/\\s+/g, ' ').trim();
  const visit = (node) => {
    if (node.nodeType !== 1 || (!node.checkVisibility() && getComputedStyle(node).display !== 'contents')) return;  // display: contents has no box of its own, its children may
    const own = [...node.childNodes].filter((n) => n.nodeType === 3).map((n) => n.data).join(' ');
    const control = ['BUTTON', 'INPUT', 'SELECT', 'TEXTAREA', 'A', 'CANVAS', 'SUMMARY'].includes(node.tagName) || node.hasAttribute('role') || node.tabIndex >= 0;
    const parts = [mask(own), ...['title', 'aria-label', 'placeholder', 'alt'].map((name) => (node.getAttribute(name) ? name + '=' + mask(node.getAttribute(name)) : ''))];
    if (node.tagName === 'SELECT') parts.push('options=' + [...node.options].map((o) => mask(o.text) + (o.disabled ? ' (off)' : '')).join('/'));
    if (node.type === 'checkbox' || node.type === 'radio') parts.push(node.checked ? 'checked' : 'unchecked');
    if (node.disabled) parts.push('disabled');
    const said = parts.filter(Boolean).join(' | ');
    if ((said && said !== '0') || control) lines.push([scope, node.tagName.toLowerCase() + (node.type && node.tagName === 'INPUT' ? ':' + node.type : ''), said].join(' | '));
    if (node.tagName !== 'SELECT') for (const child of [...(node.shadowRoot?.children ?? []), ...node.children]) visit(child);
  };
  visit(document.querySelector(root));
  return lines;
})`;

export async function inventory(url, { language = 'en', width = 1280 } = {}) {
  const address = new URL(url);
  address.searchParams.set('lang', language);
  const page = await open(address.href, { width });
  const lines = new Set(), where = `${language} ${width}`;
  const click = async (expression) => {
    const there = await page.evaluate(`(() => { const node = ${expression}; node?.click(); return Boolean(node); })()`);
    await sleep(350);
    return there;
  };
  const collect = async (scope, root = 'body') => { for (const line of await page.evaluate(`${COLLECT}(${JSON.stringify(`${where} | ${scope}`)}, '${root}')`)) lines.add(line); };
  try {
    // the plugins are loaded, an App is there and no line that was never there before has come for 2 s
    const met = new Set();
    for (let i = 0, still = 0; still < 4; ++i) {
      if (i > 80) throw new Error('the page does not come to rest in 40 s, or the recording is not connected (srf and the viewer of different versions?)');
      await sleep(500);
      const size = met.size;
      for (const line of await page.evaluate(`document.querySelectorAll('.robot-panel').forEach((panel) => { panel.open = true; }), document.querySelector('.view-tab.active') && ${PLAYING} && document.querySelector('.robot-topic') ? ${COLLECT}('') : []`)) met.add(line);
      still = met.size && met.size === size ? still + 1 : 0;
    }
    await collect('page');
    const names = (selector, key) => page.evaluate(`[...document.querySelectorAll('${selector}')].filter((n) => !n.hidden).map((n) => n.dataset.${key})`);
    const views = await names('.view-tab', 'view'), tabs = await names('.plugin-tab', 'tab');
    for (const view of views) { await click(`document.querySelector('.view-tab[data-view="${view}"]')`); await collect(`view ${view.replace(/#[0-9a-f]+/, '#id')}`, '#stage'); }
    if (views.length) await click(`document.querySelector('.view-tab[data-view="${views[0]}"]')`);
    for (const tab of tabs) { await click(`document.querySelector('.plugin-tab[data-tab="${tab}"]')`); await collect(`tab ${tab}`, '#right'); }
    for (const [name, opener] of [['views', '#view-add'], ['targets', '#target-button']]) {
      if (!await page.evaluate(`document.querySelector('${opener}')?.checkVisibility() ?? false`)) continue;
      await click(`document.querySelector('${opener}')`);
      await collect(`menu ${name}`);
      await click(`document.querySelector('${opener}')`);
    }
    if (await click("document.querySelector('.robot-topic .topic-main')")) { await sleep(700); await collect('topic window', '.modal'); }
    const troubles = page.troubles.filter((text) => !text.includes('/package/'));  // a mesh that this viewer does not have belongs to the recording, not to the page
    if (troubles.length) throw new Error(`the page has errors:\n${troubles.join('\n')}`);
  } finally { await page.close(); }
  return [...lines].sort();
}

export const lost = (before, after) => { const now = new Set(after.map((line) => line.replace(/^~/, ''))); return before.filter((line) => !line.startsWith('~') && !now.has(line)); };

/** on its own replay and its own gateway: a page that was open before changes what the next one is told */
async function fresh(program, recording, options) {
  const play = await replay(recording, '--start-paused');
  let server;
  try {
    server = await gateway(program, { server: play.server, www: new URL('../../artifacts/web/dist', import.meta.url).pathname, options: ['--security', 'off'] });
    return await inventory(server.url, options);
  } finally { await server?.stop(); play.stop(); }
}

if (import.meta.url === pathToFileURL(process.argv[1]).href) {
  const [first, second, third] = process.argv.slice(2);
  if (first === '--compare') {
    const [before, after] = [second, third].map((path) => readFileSync(path, 'utf8').split('\n').filter(Boolean));
    const gone = lost(before, after), more = lost(after, before);
    console.log([...gone.map((line) => '- ' + line), ...more.map((line) => '+ ' + line), `before ${before.length} · after ${after.length} · gone ${gone.length} · new ${more.length}`].join('\n'));
    process.exitCode = gone.length ? 1 : 0;
  } else {
    for (const language of ['en', 'ko']) for (const width of [1280, 390]) {
      const one = await fresh(first, second, { language, width }), two = await fresh(first, second, { language, width });
      const both = new Set(two.filter((line) => one.includes(line)));
      console.log([...new Set([...one, ...two])].sort().map((line) => (both.has(line) ? line : '~' + line)).join('\n'));
    }
  }
}
