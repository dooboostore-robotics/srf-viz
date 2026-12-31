// LanguageService and the short names of /i18n.js: the text in every language, the values in it. Runs in a real Chrome: node test_language.mjs <srf_viz_web>
import assert from 'node:assert/strict';
import { hasChrome, open, sleep } from './browser.mjs';
import { gateway } from './gateway.mjs';

if (!hasChrome()) { console.log('skipped: no Chrome'); process.exit(77); }
const server = await gateway(process.argv[2], { www: new URL('../../artifacts/web', import.meta.url).pathname });
const LANG = { en: { 'a.files': 'Files: %d of %s', 'a.full': '100 %' }, ko: { 'a.files': '%2$s: 파일 %1$d개, 100%%', 'a.full': '100 %' } };
const start = async (answer) => {
  const page = await open(server.url + '?lang=en&debug', { before: `{ const real = fetch; globalThis.fetch = (path, ...rest) => (path === '/lang.json' ? Promise.resolve(${answer}) : real(path, ...rest)); }` });
  for (let i = 0; i < 80 && !await page.evaluate('Boolean(globalThis.srfViz)'); ++i) await sleep(100);
  await page.evaluate("import('/i18n.js').then((names) => { Object.assign(globalThis, names); return 0; })");
  return page;
};
try {
  const page = await start(`Response.json(${JSON.stringify(LANG)})`), { evaluate } = page;
  assert.equal(await evaluate("tr('a.files', 3, 'b')"), 'Files: 3 of b');
  assert.equal(await evaluate("tr('a.full')"), '100 %');
  assert.equal(await evaluate("tr('a.none')"), 'a.none');
  // every language at once: in a template it is HTML, a name in it stays text, a text in a text follows the language
  await evaluate("globalThis.files = t('a.files', 3, '<b>'); 0");
  assert.deepEqual(await evaluate('files.in'), { en: 'Files: 3 of <b>', ko: '<b>: 파일 3개, 100%' });
  assert.equal(await evaluate('String(files)'), '<span lang="en">Files: 3 of &lt;b&gt;</span><span lang="ko">&lt;b&gt;: 파일 3개, 100%</span>');
  assert.equal(await evaluate("t((tr) => 'pak: ' + tr(files)).in.en"), 'pak: Files: 3 of <b>');
  assert.equal(await evaluate("t('a.files', 3, '$&').in.ko"), '$&: 파일 3개, 100%');
  // another language: what is asked later, and a title written before
  await evaluate("globalThis.titled = say(document.querySelector('#app').appendChild(document.createElement('p')), files, 'title'); document.querySelector('#app').changeLang('ko'); 0");
  assert.deepEqual(await evaluate("[tr('a.files', 3, 'b'), tr(files), titled.title]"), ['b: 파일 3개, 100%', '<b>: 파일 3개, 100%', '<b>: 파일 3개, 100%']);
  await page.close();

  // an old program has no texts: the page comes up with the keys and says so
  const old = await start("new Response('not found', { status: 404 })");
  assert.equal(await old.evaluate("tr('a.files')"), 'a.files');
  assert.match(await old.evaluate("document.querySelector('srf-viz-toast').textContent"), /다시 빌드.*rebuild/);
  await old.close();
  console.log('language: values, every language, names stay text, change, no texts');
} finally {
  await server.stop();
}
