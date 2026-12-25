// Starts a viewer program on a free port, attached to nothing unless told: { url, stop }
import { createServer } from 'node:net';
import { sleep, start } from './browser.mjs';

export const freePort = () => new Promise((ok) => { const server = createServer().listen(0, '127.0.0.1', () => { const { port } = server.address(); server.close(() => ok(port)); }); });

export async function gateway(program, { server, www, options = [] } = {}) {
  const port = await freePort();
  const child = start(program, ['--port', port, '--bind', '127.0.0.1', '--server', server ?? `127.0.0.1:${await freePort()}`, ...(www ? ['--www', www] : []), ...options], ['ignore', 'ignore', 'pipe']);
  let said = '';
  child.stderr.on('data', (data) => { said += data; });
  const url = `http://127.0.0.1:${port}/`;
  for (let i = 0; ; ++i) {
    if (await fetch(url).then((answer) => answer.ok, () => false)) break;
    if (child.exitCode !== null || i > 100) throw new Error(`${program} does not answer: ${said}`);
    await sleep(100);
  }
  return { url, async stop() { if (child.exitCode !== null) return; const ended = new Promise((ok) => child.on('exit', ok)); child.kill(); await ended; } };
}

/** a recording played as an App, by SRF=<srf> (built with the same srf-engine as the viewer, else they refuse each other): { server, stop } */
export async function replay(recording, ...options) {
  const port = await freePort();
  const child = start(process.env.SRF ?? 'srf', ['bag', 'play', recording, '--port', port, '--host', '127.0.0.1', '--security', 'off', ...options], ['pipe', 'ignore', 'ignore']);
  await sleep(1500);
  return { server: `127.0.0.1:${port}`, stop: () => child.kill() };
}
/** in the page: the App of replay() is connected */
export const PLAYING = "document.querySelector('.robot-panel[data-robot^=\"srf_bag_play#\"]')";
