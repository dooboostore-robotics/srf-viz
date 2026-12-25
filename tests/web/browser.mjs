// A headless Chrome of our own over its debugging port: nothing to install. CHROME=<path> when it is not google-chrome.
import { spawn, spawnSync } from 'node:child_process';
import { mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';

const CHROME = process.env.CHROME ?? 'google-chrome';
/** a program that ends with this one, also when a test throws or is stopped */
export function start(program, options, stdio) {
  const child = spawn(program, options.map(String), { stdio });
  children.push(child);
  return child;
}
const children = [];
process.on('exit', () => { for (const child of children) child.kill(); });
for (const signal of ['SIGTERM', 'SIGINT']) process.once(signal, () => process.exit(1));
export const sleep = (ms) => new Promise((ok) => setTimeout(ok, ms));
export const hasChrome = () => spawnSync(CHROME, ['--version']).status === 0;

/** a page: { evaluate, send, troubles, picture, close }. before: a script that runs before the page's own. files: { '/path.js': text } answered in place of the server */
export async function open(url, { width = 1280, height = 800, before = '', files = {}, flags = ['--disable-gpu'] } = {}) {
  const profile = mkdtempSync(join(tmpdir(), 'srf-viz-chrome-'));
  const chrome = start(CHROME, ['--headless=new', '--no-first-run', '--remote-debugging-port=0', `--user-data-dir=${profile}`, ...flags, 'about:blank']);
  const address = await new Promise((ok, no) => {
    let text = '';
    chrome.on('error', no);
    chrome.on('exit', () => no(new Error('Chrome ended: ' + text.slice(-300))));
    chrome.stderr.on('data', (data) => { const found = (text += data).match(/ws:\S+/); if (found) ok(new URL(found[0])); });
  });
  const page = (await (await fetch(`http://${address.host}/json`)).json()).find((t) => t.type === 'page');
  const socket = new WebSocket(page.webSocketDebuggerUrl);
  await new Promise((ok) => { socket.onopen = ok; });
  const waiting = new Map(), troubles = [];
  let id = 0;
  socket.onmessage = ({ data }) => {
    const { id: which, method, params, result, error } = JSON.parse(data);
    waiting.get(which)?.(error ? { error } : result);
    waiting.delete(which);
    if (method === 'Fetch.requestPaused') {
      const path = new URL(params.request.url).pathname;
      send('Fetch.fulfillRequest', { requestId: params.requestId, responseCode: 200, body: Buffer.from(files[path]).toString('base64'),
        responseHeaders: [{ name: 'Content-Type', value: path.endsWith('.json') ? 'application/json' : 'text/javascript' }] });
    }
    if (method === 'Runtime.exceptionThrown') troubles.push(params.exceptionDetails.exception?.description ?? params.exceptionDetails.text);
    if (method === 'Log.entryAdded' && params.entry.level === 'error') troubles.push(`${params.entry.text} ${params.entry.url ?? ''}`);  // the script policy, a missing file
    if (method === 'Runtime.consoleAPICalled' && params.type === 'error') troubles.push(params.args.map((a) => a.value ?? a.description).join(' '));
  };
  const send = (method, params = {}) => new Promise((ok) => { waiting.set(++id, ok); socket.send(JSON.stringify({ id, method, params })); });
  for (const domain of ['Runtime', 'Log', 'Page', 'Network']) await send(`${domain}.enable`);
  await send('Emulation.setDeviceMetricsOverride', { width, height, deviceScaleFactor: 1, mobile: width < 800 });
  if (Object.keys(files).length) await send('Fetch.enable', { patterns: Object.keys(files).map((path) => ({ urlPattern: '*' + path })) });
  // what the script policy stops is a trouble also when the caller swallows the error: www/parts.js holds SWC functions with new Function that our elements must not reach
  const watch = "addEventListener('securitypolicyviolation', (event) => console.error('the script policy stopped ' + event.blockedURI + ' at ' + event.sourceFile + ':' + event.lineNumber));";
  await send('Page.addScriptToEvaluateOnNewDocument', { source: watch + before });
  await send('Page.navigate', { url });
  return {
    send, troubles,
    async evaluate(expression) {
      const { result, exceptionDetails } = await send('Runtime.evaluate', { expression, awaitPromise: true, returnByValue: true, allowUnsafeEvalBlockedByCSP: false });
      if (exceptionDetails) throw new Error(exceptionDetails.exception?.description ?? exceptionDetails.text);
      return result.value;
    },
    picture: async (path) => writeFileSync(path, Buffer.from((await send('Page.captureScreenshot', { format: 'png' })).data, 'base64')),
    async close() {
      socket.close();
      const ended = new Promise((ok) => chrome.on('exit', ok));
      chrome.kill();
      await ended;
      rmSync(profile, { recursive: true, force: true, maxRetries: 5 });
    },
  };
}
