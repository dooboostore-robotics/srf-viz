// How fast the web viewer is: run it before and after a change on the same computer, both with nothing else running.
//   [PICTURE=/tmp/speed] SRF=<srf> node speed.mjs <a viz-web program> <recording.mcap>
// Compare only numbers of the same hour: a busy computer moves them by half.
// first picture: from the address to the first view on screen, middle of 5, over a 20 Mbit/s line · long tasks: over 50 ms, while loading
// frames: pictures per second and the longest wait between two while the recording plays (SwiftShader draws when there is no GPU: compare only with itself)
import { open, sleep } from './browser.mjs';
import { gateway, PLAYING, replay } from './gateway.mjs';

const [program, recording] = process.argv.slice(2);
const middle = (values) => values.toSorted((a, b) => a - b)[values.length >> 1];
const play = await replay(recording, '--loop');
const WATCH = `globalThis.seen = { long: [], first: 0 };
new PerformanceObserver((list) => { for (const entry of list.getEntries()) seen.long.push(Math.round(entry.duration)); }).observe({ type: 'longtask', buffered: true });
const look = setInterval(() => { if (document.querySelector('.view-tab.active')) { clearInterval(look); requestAnimationFrame(() => { seen.first = Math.round(performance.now()); }); } }, 10);`;
let server;
const launch = () => gateway(program, { server: play.server, www: new URL('../../artifacts/web/dist', import.meta.url).pathname, options: ['--security', 'off'] });
try {
  const first = [], long = [], bytes = [];
  for (let i = 0; i < 5; ++i) {
    server = await launch();  // a new one each time: requests that the page before left behind would be answered first
    const page = await open('about:blank', { before: WATCH });
    await page.send('Network.emulateNetworkConditions', { offline: false, latency: 5, downloadThroughput: 20e6 / 8, uploadThroughput: 20e6 / 8 });
    await page.send('Page.navigate', { url: server.url });
    await sleep(5000);
    const seen = await page.evaluate('({ ...seen, bytes: performance.getEntriesByType("resource").filter((r) => /[.](js|mjs|css)$/.test(r.name)).reduce((sum, r) => sum + r.transferSize, 0) })');
    if (!seen.first) throw new Error('no view on screen after 5 s');
    first.push(seen.first); long.push(seen.long.length); bytes.push(seen.bytes);
    await page.close();
    await server.stop();
  }
  server = await launch();
  console.log(`first picture ${middle(first)} ms (${first.join(' ')}) · long tasks ${middle(long)} (${long.join(' ')}) · js and css ${Math.round(middle(bytes) / 1000)} kB`);
  const page = await open(`${server.url}?view=3d@*`, { flags: ['--use-angle=swiftshader', '--enable-unsafe-swiftshader'] });
  await sleep(6000);
  if (!await page.evaluate(`Boolean(${PLAYING})`)) throw new Error('the recording is not connected (srf and the viewer of different versions?)');
  const shape = `[...document.querySelectorAll('select')].find((s) => [...s.options].some((o) => o.text === 'Voxels'))`;
  for (const mode of await page.evaluate(`[...(${shape}?.options ?? [])].map((o) => o.value)`)) {
    await page.evaluate(`(() => { const node = ${shape}; node.value = ${JSON.stringify(mode)}; node.dispatchEvent(new Event('change', { bubbles: true })); })()`);
    await sleep(3000);
    const waits = await page.evaluate(`new Promise((done) => { const waits = []; let last = performance.now(); const end = last + 10000;
      const step = (now) => { waits.push(now - last); last = now; now < end ? requestAnimationFrame(step) : done(waits.slice(1)); }; requestAnimationFrame(step); })`);
    if (process.env.PICTURE) await page.picture(`${process.env.PICTURE}-${mode}.png`);  // look: an empty view is always fast
    console.log(`3D ${mode}: ${(waits.length / 10).toFixed(1)} frames/s · longest wait ${Math.round(Math.max(...waits))} ms`);
  }
  await page.close();
} finally { await server?.stop(); play.stop(); }
