// What esbuild has to know about srf-viz: which imports are served by the viewer and stay outside of a file, and where the sources of SWC are.
// build.mjs here (the page) and viz/web/front/build.mjs of every library and app (its panels) use it
import { spawnSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { existsSync, mkdirSync, readFileSync, readdirSync, writeFileSync } from 'node:fs';
import { createRequire } from 'node:module';
import { basename, dirname, join, relative, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

export const here = dirname(fileURLToPath(import.meta.url)), src = join(here, 'src');
export const packages = resolve(here, '../../../../dooboostore-develop/packages');

// Plugins of other repositories import these by their address, workers load two of them and /plugins.json names the last two: never a second copy inside another file
export const MODULES = new Map([
  ['swc', 'swc'],
  ['utils/i18n', 'i18n'],
  ...['mesh3d', 'points3d', 'splats3d', 'hole_fill', 'mesh_read', 'point_boxes', 'pose', 'scene3d', 'tip_handle'].map((name) => ['draw/' + name, name]),
  ...['device_status', 'fill_choice', 'util'].map((name) => ['plugin-parts/' + name, 'plugins/' + name]),
  ...['apps', 'diagnostics'].map((name) => ['plugins/' + name, 'plugins/' + name]),
]);
const addressOf = (file) => MODULES.get(relative(src, file).replaceAll('\\', '/').replace(/\.ts$/, ''));

// A plugin lives in the window of its host: host.window, host.window.document. A name declared in the file itself (const { document } = host.window) is not the global one, so esbuild has to say which is which
const GLOBALS = ['window', 'document', 'globalThis', 'localStorage', 'location', 'confirm', 'setInterval', 'requestAnimationFrame'];
const globalIn = async (esbuild, path) => {
  const { code } = await esbuild.transform(readFileSync(path, 'utf8'), { loader: 'ts', define: Object.fromEntries(GLOBALS.map((name) => [name, '__global_' + name])), tsconfigRaw: { compilerOptions: { experimentalDecorators: true } } });
  return code.match(/\b__global_(\w+)/)?.[1];
};

// library: true for the panels of a library or an app
export const resolver = (library = false) => ({
  name: 'srf-viz',
  setup(build) {
    build.onLoad({ filter: library ? /\.ts$/ : /[\\/]src[\\/]plugin(s|-parts)[\\/].*\.ts$/ }, async ({ path }) => {
      const name = !path.startsWith(packages) && await globalIn(build.esbuild, path);
      return name ? { errors: [{ text: `the global ${name}: a plugin takes that of its host (host.window)`, location: { file: relative(build.initialOptions.absWorkingDir, path) } }] } : undefined;
    });
    build.onResolve({ filter: /^\/vendor\// }, ({ path }) => ({ path, external: true }));  // served as they are: a panel loads xterm when its terminal opens
    build.onResolve({ filter: /^\.\.?\// }, ({ path, resolveDir, kind }) => {
      const name = addressOf(resolve(resolveDir, path));
      if (kind !== 'entry-point' && name) return { path: `/${name}.js`, external: true };
    });
    // a library writes srf-viz/util, srf-viz/i18n, srf-viz/points3d … (the same names in tsconfig.json)
    build.onResolve({ filter: /^srf-viz\// }, ({ path }) => {
      const name = [...MODULES.values()].find((served) => basename(served) === path.slice('srf-viz/'.length));
      return name ? { path: `/${name}.js`, external: true } : { errors: [{ text: `srf-viz serves no ${path}` }] };
    });
    // what another library exports: srf-map, openarm-srf → its file, served by the same viewer
    build.onResolve({ filter: /^(srf-[^/]+|[^/@]+-srf)$/ }, ({ path }) => (library && existsSync(join(here, '../../../..', path, 'viz/web/front/index.ts'))
      ? { path: `/${path.replaceAll('-', '_')}.js`, external: true } : { errors: [{ text: `no ${path}/viz/web/front/index.ts next to srf-viz` }] }));
    // SWC is compiled into swc.js from the sources of the packages checkout next to srf-viz: nothing is built or installed in it
    build.onResolve({ filter: /^@dooboostore\// }, ({ path, importer }) => {
      const [, name, ...rest] = path.split('/');
      const inSwc = importer === join(src, 'swc.ts') || (importer.startsWith(packages) && !importer.includes('simple-web-component-library'));
      if (!inSwc && name === 'simple-web-component') return { path: '/swc.js', external: true };
      if (!inSwc && (name.startsWith('core') || name === 'simple-boot')) return library ? { errors: [{ text: `${path} is not served: take it from @dooboostore/simple-web-component` }] } : { path: '/swc.js', external: true };
      const base = join(packages, '@dooboostore', name, 'src', ...rest);
      const file = [`${base}.ts`, join(base, 'index.ts')].find(existsSync);
      return file ? { path: file } : { errors: [{ text: `no source for ${path} in ${packages}` }] };
    });
    // the packages checkout has no node_modules: its only outside import comes from ours
    build.onResolve({ filter: /^reflect-metadata$/ }, () => ({ path: join(here, 'node_modules/reflect-metadata/Reflect.js') }));
  },
});

export const files = (folder) => readdirSync(folder, { recursive: true, withFileTypes: true }).filter((f) => f.isFile() && f.name !== '.DS_Store')
  .map((f) => relative(folder, join(f.parentPath, f.name)).replaceAll('\\', '/')).filter((name) => !name.startsWith('node_modules/')).sort();

// tests/web/test_built.py works these out again without Node
export const sha = (folder, names) => names.reduce((hash, name) => hash.update(name + '\n').update(readFileSync(join(folder, name))), createHash('sha256')).digest('hex');

// For viz/web/front/build.mjs of a library or an app: checks the types, and writes the file with the hashes that tests/web/test_built.py reads
export const srfViz = {
  name: 'srf-viz-library',
  setup(build) {
    const web = build.initialOptions.absWorkingDir;
    build.initialOptions.write = false;
    resolver(true).setup(build);
    build.onStart(() => {
      const { error, stdout } = spawnSync(process.execPath, [createRequire(join(web, 'package.json')).resolve('typescript/bin/tsc'), '--noEmit'], { cwd: web, encoding: 'utf8' });
      if (error) throw error;
      return { errors: stdout.split('\n').filter((line) => /^[^ .]/.test(line)).map((text) => ({ text })) };  // what starts with ../ is not of the library
    });
    build.onEnd(({ errors, outputFiles }) => {
      if (errors.length) return;
      const [{ path, text }] = outputFiles, sources = files(web).filter((name) => name.endsWith('.ts') || name === 'build.mjs');
      mkdirSync(dirname(path), { recursive: true });
      writeFileSync(path, `// made from viz/web/front by build.mjs · src ${sha(web, sources)} · js ${createHash('sha256').update(text).digest('hex')}\n${text}`);
    });
  },
};
