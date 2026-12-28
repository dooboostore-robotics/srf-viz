// src and assets → artifacts/web: the whole page that the viewer serves (committed, so building and running a viewer needs no Node).
//   src/index.html   → index.html, with the line that loads app.js
//   src/index.ts     → app.js, with everything that only the page uses
//   src/swc.ts       → swc.js, SWC, for the page and the plugins
//   src/<MODULES>    → <name>.js, a file each. src/plugin-parts → plugins/: a plugin finds its parts next to itself (./util.js)
//   assets/*         → as they are
import * as esbuild from 'esbuild';
import { execFileSync } from 'node:child_process';
import { cpSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { MODULES, files, here, packages, resolver, sha, src } from './esbuild_plugin.mjs';

const assets = join(here, 'assets'), out = resolve(process.argv[2] ?? join(here, '../../../artifacts/web'));

const { outputFiles } = await esbuild.build({
  absWorkingDir: here,
  entryPoints: [['index', 'app'], ...MODULES].map(([source, name]) => ({ in: join(src, source + '.ts'), out: name })),
  outdir: out,
  bundle: true, format: 'esm', target: 'es2022', charset: 'utf8', legalComments: 'none', minify: true,
  tsconfigRaw: { compilerOptions: { experimentalDecorators: true, useDefineForClassFields: false } },
  plugins: [resolver()],
  logLevel: 'error',
  write: false,
}).catch(() => process.exit(1));  // esbuild has said why, and what was built stays as it was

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
  build: sha(here, ['build.mjs', 'esbuild_plugin.mjs']), src: sha(src, files(src)), assets: sha(assets, files(assets)), built: sha(out, files(out)),
}, null, 2) + '\n');
