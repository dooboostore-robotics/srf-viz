// HTTPS as a phone meets it: this PC's own name, its certificate, the PIN page, then the page and its WebSocket. Runs in a real Chrome: node test_https.mjs <srf_viz_web>
// Chrome is told the key of this one certificate, because it reads trusted authorities only from the system. That authority.crt is enough to trust it: test_tls.cpp
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { createHash, X509Certificate } from 'node:crypto';
import { mkdtempSync, readFileSync, rmSync } from 'node:fs';
import { hostname, tmpdir } from 'node:os';
import { join } from 'node:path';
import { hasChrome, open, sleep, start } from './browser.mjs';
import { freePort, gateway } from './gateway.mjs';

if (!hasChrome() || spawnSync('script', ['--version']).status !== 0) { console.log('skipped: no Chrome or no script (util-linux)'); process.exit(77); }
const program = process.argv[2], www = new URL('../../artifacts/web', import.meta.url).pathname;
const temporary = mkdtempSync(join(tmpdir(), 'srf-viz-https-')), folder = join(temporary, 'https');
const made = spawnSync(program, ['--make-certificate', folder], { encoding: 'utf8' });
if (made.stderr.includes('OpenSSL')) { rmSync(temporary, { recursive: true }); console.log('skipped: built without OpenSSL'); process.exit(77); }
const certificate = new X509Certificate(readFileSync(join(folder, 'server.crt')));
const key = createHash('sha256').update(certificate.publicKey.export({ type: 'spki', format: 'der' })).digest('base64');
const name = `${hostname().toLowerCase()}.local`;
const flags = ['--disable-gpu', `--host-resolver-rules=MAP ${name} 127.0.0.1`, `--ignore-certificate-errors-spki-list=${key}`];
const SENSORS = '[isSecureContext, typeof navigator.mediaDevices, location.protocol]';

const port = await freePort();
// in a terminal of its own (script): the PIN is written only there
const viewer = start('script', ['-qfec', `'${program}' --port ${port} --server 127.0.0.1:${await freePort()} --www '${www}' --https '${folder}' --lang en`, '/dev/null'], ['ignore', 'pipe', 'ignore']);
let said = '';
viewer.stdout.on('data', (data) => { said += data; });
const ended = new Promise((ok) => viewer.on('exit', ok));
let page, plain;
try {
  assert.equal(made.status, 0, made.stderr);
  for (let i = 0; i < 100 && !/PIN \d{6}/.test(said); ++i) await sleep(100);
  const pin = said.match(/PIN (\d{6})/)?.[1];
  assert.ok(pin, 'the PIN in the terminal');
  assert.ok(said.includes(`https://localhost:${port}/`));

  page = await open(`http://${name}:${port}/?lang=en`, { flags });  // typed without the s
  for (let i = 0; i < 50 && !await page.evaluate("location.protocol === 'https:' && Boolean(document.querySelector('#pin'))"); ++i) await sleep(100);
  assert.deepEqual(await page.evaluate(SENSORS), [true, 'object', 'https:']);
  await page.evaluate(`{ const input = document.querySelector('#pin'); input.value = '${pin}'; input.dispatchEvent(new Event('input')); } 0`);
  const connected = "document.querySelector('#ws-dot')?.className === 'dot on'";
  for (let i = 0; i < 100 && !await page.evaluate(connected).catch(() => false); ++i) await sleep(100);
  assert.equal(await page.evaluate(connected), true, 'the WebSocket is connected');
  assert.deepEqual(await page.evaluate(SENSORS), [true, 'object', 'https:']);
  assert.equal(await page.evaluate('document.cookie'), '');  // HttpOnly
  const { cookies } = await page.send('Network.getCookies');
  assert.deepEqual(cookies.map(({ name, secure, httpOnly, sameSite }) => [name, secure, httpOnly, sameSite]), [[`__Host-srf_viz_${port}`, true, true, 'Strict']]);
  assert.equal(await page.evaluate("fetch('/certificate').then((answer) => answer.arrayBuffer()).then((bytes) => bytes.byteLength)"), new X509Certificate(readFileSync(join(folder, 'authority.crt'))).raw.length);
  assert.deepEqual(page.troubles, []);
  await page.close();

  // what it is for: the same name over HTTP gives no camera, no microphone and no motion
  plain = await gateway(program, { www });
  page = await open(plain.url.replace('127.0.0.1', name), { flags });
  await sleep(500);
  assert.deepEqual(await page.evaluate(SENSORS), [false, 'undefined', 'http:']);
  console.log('https: sent on from http, secure context, PIN, cookie, WebSocket, certificate');
} finally {
  await page?.close().catch(() => {});
  await plain?.stop();
  viewer.kill();
  await ended;
  rmSync(temporary, { recursive: true, force: true });
}
