// src and assets → artifacts/web: the whole page that the viewer serves (committed, so building and running a viewer needs no Node).
//   src/index.html   → index.html, with the line that loads app.js
//   src/index.ts     → app.js, with everything that only the page uses
//   src/swc.ts       → swc.js, SWC, for the page and the plugins
//   src/<MODULES>    → <name>.js, a file each. src/plugin-parts → plugins/: a plugin finds its parts next to itself (./util.js)
//   assets/*         → as they are
// --library <folder>: <folder>/viz/web/index.ts → <folder>/artifacts/viz/web/<library>.js, the panels of a library in one file (committed there). What srf-viz serves stays outside of it
import { execFileSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { createRequire } from 'node:module';
import { cpSync, existsSync, mkdirSync, readFileSync, readdirSync, rmSync, writeFileSync } from 'node:fs';
import { basename, dirname, join, relative, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const here = dirname(fileURLToPath(import.meta.url)), src = join(here, 'src'), assets = join(here, 'assets');
const library = process.argv[2] === '--library' ? resolve(process.argv[3]) : '';
const out = library ? join(library, 'artifacts/viz/web') : resolve(process.argv[2] ?? join(here, '../../../artifacts/web'));
const { build } = createRequire(join(library ? join(library, 'viz/web') : here, 'package.json'))('esbuild');  // a library is a pnpm project of its own, with its own esbuild
const packages = resolve(here, '../../../../dooboostore-develop/packages');

// Plugins of other repositories import these by their address, workers load two of them and /plugins.json names the last two: never a second copy inside another file
const MODULES = new Map([
  ['swc', 'swc'],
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
    // a library writes srf-viz/util, srf-viz/i18n, srf-viz/points3d … (the same names in tsconfig.json)
    build.onResolve({ filter: /^srf-viz\// }, ({ path }) => {
      const name = [...MODULES.values()].find((served) => basename(served) === path.slice('srf-viz/'.length));
      return name ? { path: `/${name}.js`, external: true } : { errors: [{ text: `srf-viz serves no ${path}` }] };
    });
    // what another library exports: srf-map → its file, served by the same viewer
    build.onResolve({ filter: /^srf-[^/]+$/ }, ({ path }) => (library && existsSync(join(library, '..', path, 'viz/web/index.ts'))
      ? { path: `/${path.replaceAll('-', '_')}.js`, external: true } : { errors: [{ text: `no ${path}/viz/web/index.ts next to the library` }] }));
    // SWC is compiled into swc.js from the sources of the packages checkout next to srf-viz: nothing is built or installed in it
    build.onResolve({ filter: /^@dooboostore\// }, ({ path, importer }) => {
      const [, name, ...rest] = path.split('/');
      const inSwc = importer === join(src, 'swc.ts') || (importer.startsWith(packages) && !importer.includes('simple-web-component-library'));
      if (!inSwc && name === 'simple-web-component') return { path: '/swc.js', external: true };
      if (!inSwc && name.startsWith('core')) return library ? { errors: [{ text: `${path} is not served: take it from @dooboostore/simple-web-component` }] } : { path: '/swc.js', external: true };
      const base = join(packages, '@dooboostore', name, 'src', ...rest);
      const file = [`${base}.ts`, join(base, 'index.ts')].find(existsSync);
      return file ? { path: file } : { errors: [{ text: `no source for ${path} in ${packages}` }] };
    });
    // the packages checkout has no node_modules: its only outside import comes from ours
    build.onResolve({ filter: /^reflect-metadata$/ }, () => ({ path: join(here, 'node_modules/reflect-metadata/Reflect.js') }));
  },
};

const files = (folder) => readdirSync(folder, { recursive: true, withFileTypes: true }).filter((f) => f.isFile() && f.name !== '.DS_Store')
  .map((f) => relative(folder, join(f.parentPath, f.name)).replaceAll('\\', '/')).filter((name) => !name.startsWith('node_modules/')).sort();

// tests/web/test_built.py works these out again without Node
const sha = (folder, names) => names.reduce((hash, name) => hash.update(name + '\n').update(readFileSync(join(folder, name))), createHash('sha256')).digest('hex');

const { outputFiles } = await build({
  absWorkingDir: here,
  entryPoints: library ? [{ in: join(library, 'viz/web/index.ts'), out: basename(library).replaceAll('-', '_') }]
    : [['index', 'app'], ...MODULES].map(([source, name]) => ({ in: join(src, source + '.ts'), out: name })),
  outdir: out,
  bundle: true, format: 'esm', target: 'es2022', charset: 'utf8', legalComments: 'none', minify: true,
  tsconfigRaw: { compilerOptions: { experimentalDecorators: true, useDefineForClassFields: false } },
  external: ['/vendor/*'],  // served as they are: a panel loads xterm when its terminal opens
  plugins: [resolver],
  logLevel: 'error',
  write: false,
}).catch(() => process.exit(1));  // esbuild has said why, and what was built stays as it was

if (library) {
  const [{ path, text }] = outputFiles, web = join(library, 'viz/web');
  mkdirSync(out, { recursive: true });
  writeFileSync(path, `// made from viz/web by srf-viz/src/web/front/build.sh --library · src ${sha(web, files(web).filter((name) => name.endsWith('.ts')))} · js ${createHash('sha256').update(text).digest('hex')}\n${text}`);
  process.exit();
}

rmSync(out, { recursive: true, force: true });
cpSync(assets, out, { recursive: true, filter: (from) => !from.endsWith('.DS_Store') });
writeFileSync(join(out, 'index.html'), readFileSync(join(src, 'index.html'), 'utf8').replace('</head>', '    <script type="module" src="/app.js"></script>\n</head>'));
for (const { path, contents } of outputFiles) {
  mkdirSync(dirname(path), { recursive: true });
  writeFileSync(path, contents);
}

// swc.js carries their code, so their licences go with it
writeFileSync(join(out, 'swc.js.LICENSE.txt'), [
  ['@dooboostore/core, core-web, simple-boot, simple-web-component', join(packages, 'LICENSE.md')], ['reflect-metadata', join(here, 'node_modules/reflect-metadata/LICENSE')], ['@ungap/custom-elements', join(here, 'node_modules/@ungap/custom-elements/LICENSE')],
].map(([name, file]) => `${name}\n\n${readFileSync(file, 'utf8').trim()}\n`).join('\n---\n\n'));

const git = (...args) => execFileSync('git', ['-C', packages, ...args], { encoding: 'utf8' }).trim();
writeFileSync(join(out, 'build.json'), JSON.stringify({
  packages: git('rev-parse', 'HEAD') + (git('status', '--porcelain') ? '+changes' : ''),
  build: sha(here, ['build.mjs']), src: sha(src, files(src)), assets: sha(assets, files(assets)), built: sha(out, files(out)),
}, null, 2) + '\n');
