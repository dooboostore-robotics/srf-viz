// A page for one built plugin file where only the host is played: test_web.mjs of a library or an app brings its host and its presses, this the rest. In a real Chrome, without a viewer
import { readFile } from 'node:fs/promises';
import { createServer } from 'node:http';
import { fileURLToPath } from 'node:url';
import { hasChrome, open } from './browser.mjs';

const WWW = fileURLToPath(new URL('../../artifacts/web', import.meta.url)), HTML = '<!doctype html><link rel="icon" href="data:,"><body>';

// runs in the browser: what every played host needs
const TOOLS = () => {
  const words = (what) => (typeof what === 'function' ? what(words) : String(what)), app = document.createElement('div');  // no texts here: their keys are seen
  app.id = 'app';
  app.simpleApplication = { sim: () => ({ t: words, tr: words, say: (node, text, shown = 'textContent') => { node[shown] = words(text); return node; } }) };
  document.body.append(app);
  globalThis.wait = (ms) => new Promise((ok) => setTimeout(ok, ms));
  /** like an Observable of the host: next(value) tells all who subscribed */
  globalThis.told = () => { const all = new Set(); return { subscribe: (one) => { all.add(one); return { unsubscribe: () => all.delete(one) }; }, next: (value) => { for (const one of all) one(value); } }; };
};

/** files: { '/panel.js': the path of the built file }, the rest comes from artifacts/web. Gives a page of browser.mjs; its scripts have wait(ms), told() and an #app. Without Chrome the test ends here */
export async function playPage(files) {
  if (!hasChrome()) { console.log('no Chrome: skipped'); process.exit(0); }
  const server = createServer(async (request, response) => {
    const { pathname } = new URL(request.url, 'http://page'), html = pathname === '/';
    const text = html ? HTML : await readFile(files[pathname] ?? WWW + pathname).catch(() => null);
    response.writeHead(text === null ? 404 : 200, { 'content-type': html ? 'text/html' : 'text/javascript' }).end(text);
  }).listen(0, '127.0.0.1');
  await new Promise((ok) => server.once('listening', ok));
  const page = await open(`http://127.0.0.1:${server.address().port}/`);
  await page.evaluate(`(${TOOLS})()`);
  return { ...page, async close() { await page.close(); server.close(); } };
}
