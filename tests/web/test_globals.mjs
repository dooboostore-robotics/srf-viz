// A plugin that takes the global window or document is not built (esbuild_plugin.mjs), one that takes them from its host is. Without a browser: node test_globals.mjs
import assert from 'node:assert/strict';
import { mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import { createRequire } from 'node:module';
import { tmpdir } from 'node:os';
import { join } from 'node:path';

const front = new URL('../../src/web/front/', import.meta.url);
let esbuild;
try { esbuild = createRequire(front).resolve('esbuild'); } catch { console.log('skipped: no esbuild, run src/web/front/build.sh'); process.exit(77); }
const { build } = (await import(esbuild)).default, { resolver } = await import(new URL('esbuild_plugin.mjs', front));

const folder = mkdtempSync(join(tmpdir(), 'srf-viz-globals-'));
const wrong = async (source) => {
  writeFileSync(join(folder, 'index.ts'), 'export default 1;\nimport "./part.ts";');
  writeFileSync(join(folder, 'part.ts'), source);
  const { errors } = await build({ absWorkingDir: folder, entryPoints: ['index.ts'], bundle: true, format: 'esm', write: false, logLevel: 'silent', plugins: [resolver(true)] }).catch((error) => error);
  return errors.map(({ text, location }) => `${location.file}: ${text.split(':')[0]}`);
};
try {
  for (const source of ['window.setInterval(() => {}, 1);', 'export const at = () => document.body;', 'export const both = { document };', 'export const f = (window: Window) => window.name; export const g = () => window.name;'])
    assert.deepEqual(await wrong(source), ['part.ts: the global ' + (source.includes('document') ? 'document' : 'window')], source);
  assert.deepEqual(await wrong('localStorage.clear();'), ['part.ts: the global localStorage']);
  for (const source of ['export const f = ({ window }: SrfViz.Host) => window.document.body;', 'export const make = (document: Document) => document.body;', 'type W = typeof window; export let w: W;  // window', "export const text = 'window.document';"])
    assert.deepEqual(await wrong(source), [], source);
  console.log('globals: window and document only from the host');
} finally { rmSync(folder, { recursive: true }); }
