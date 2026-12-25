// src and assets → dist: the whole page that the viewer serves (committed, so building and running a viewer needs no Node).
//   src/index.html   → dist/index.html, with the line that loads app.js
//   src/index.ts     → dist/app.js, with everything that only the page uses, SWC too
//   src/<MODULES>    → dist/<name>.js, a file each. src/plugin-parts → dist/plugins: a plugin finds its parts next to itself (./util.js)
//   assets/*         → dist/*, as they are
import * as esbuild from 'esbuild';
import { execFileSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { cpSync, existsSync, mkdirSync, readFileSync, readdirSync, rmSync, writeFileSync } from 'node:fs';
import { dirname, join, relative, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const here = dirname(fileURLToPath(import.meta.url)), src = join(here, 'src'), assets = join(here, 'assets');
const out = resolve(process.argv[2] ?? join(here, 'dist'));
const packages = resolve(here, '../../../dooboostore-develop/packages');

// Plugins of other repositories import these by their address, workers load two of them and /plugins.json names the last two: never a second copy inside another file
const MODULES = new Map([
  ['utils/i18n', 'i18n'],
  ...['mesh3d', 'points3d', 'splats3d', 'hole_fill', 'point_boxes'].map((name) => ['draw/' + name, name]),
  ...['fill_choice', 'util'].map((name) => ['plugin-parts/' + name, 'plugins/' + name]),
  ...['apps', 'diagnostics'].map((name) => ['plugins/' + name, 'plugins/' + name]),
]);
const addressOf = (file) => MODULES.get(relative(src, file).replaceAll('\\', '/').replace(/\.ts$/, ''));

const resolver = {
  name: 'srf-viz',
  setup(build) {
    build.onResolve({ filter: /^\.\.?\// }, ({ path, resolveDir, kind }) => {
      const name = addressOf(resolve(resolveDir, path));
      if (kind !== 'entry-point' && name) return { path: `/${name}.js`, external: true };
    });
    // SWC is compiled from the sources of the packages checkout next to srf-viz: nothing is built or installed in it
    build.onResolve({ filter: /^@dooboostore\// }, ({ path }) => {
      const [, name, ...rest] = path.split('/');
      const base = join(packages, '@dooboostore', name, 'src', ...rest);
      const file = [`${base}.ts`, join(base, 'index.ts')].find(existsSync);
      return file ? { path: file } : { errors: [{ text: `no source for ${path} in ${packages}` }] };
    });
    // the packages checkout has no node_modules: its only outside import comes from ours
    build.onResolve({ filter: /^reflect-metadata$/ }, () => ({ path: join(here, 'node_modules/reflect-metadata/Reflect.js') }));
  },
};

const files = (folder) => readdirSync(folder, { recursive: true, withFileTypes: true }).filter((f) => f.isFile() && f.name !== '.DS_Store')
  .map((f) => relative(folder, join(f.parentPath, f.name)).replaceAll('\\', '/')).sort();

const { outputFiles } = await esbuild.build({
  absWorkingDir: here,
  entryPoints: [['index', 'app'], ...MODULES].map(([source, name]) => ({ in: join(src, source + '.ts'), out: name })),
  outdir: out,
  bundle: true, format: 'esm', target: 'es2022', charset: 'utf8', legalComments: 'none', minify: true,
  tsconfigRaw: { compilerOptions: { experimentalDecorators: true, useDefineForClassFields: false } },
  plugins: [resolver],
  logLevel: 'error',
  write: false,
}).catch(() => process.exit(1));  // esbuild has said why, and dist stays as it was

rmSync(out, { recursive: true, force: true });
cpSync(assets, out, { recursive: true, filter: (from) => !from.endsWith('.DS_Store') });
writeFileSync(join(out, 'index.html'), readFileSync(join(src, 'index.html'), 'utf8').replace('</head>', '    <script type="module" src="/app.js"></script>\n</head>'));
for (const { path, contents } of outputFiles) {
  mkdirSync(dirname(path), { recursive: true });
  writeFileSync(path, contents);
}

// app.js carries their code, so their licences go with it
writeFileSync(join(out, 'app.js.LICENSE.txt'), [
  ['@dooboostore/core, core-web, simple-web-component, simple-web-component-library', join(packages, 'LICENSE.md')], ['reflect-metadata', join(here, 'node_modules/reflect-metadata/LICENSE')], ['@ungap/custom-elements', join(here, 'node_modules/@ungap/custom-elements/LICENSE')],
].map(([name, file]) => `${name}\n\n${readFileSync(file, 'utf8').trim()}\n`).join('\n---\n\n'));

// tests/web/test_built.py works these out again without Node
const sha = (folder, names) => names.reduce((hash, name) => hash.update(name + '\n').update(readFileSync(join(folder, name))), createHash('sha256')).digest('hex');
const git = (...args) => execFileSync('git', ['-C', packages, ...args], { encoding: 'utf8' }).trim();
writeFileSync(join(out, 'build.json'), JSON.stringify({
  packages: git('rev-parse', 'HEAD') + (git('status', '--porcelain') ? '+changes' : ''),
  build: sha(here, ['build.mjs']), src: sha(src, files(src)), assets: sha(assets, files(assets)), dist: sha(out, files(out)),
}, null, 2) + '\n');
