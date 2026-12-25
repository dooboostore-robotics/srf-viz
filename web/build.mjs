// web/src → www/parts.js (committed, so building and running a viewer needs no Node).
import { execFileSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { readFileSync, readdirSync, writeFileSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { bundle, packages } from './bundle.mjs';

const here = dirname(fileURLToPath(import.meta.url));
const out = resolve(process.argv[2] ?? join(here, '../www'));
await bundle('src/parts.ts', join(out, 'parts.js'));

// parts.js carries their code, so their licences go with it
writeFileSync(join(out, 'parts.js.LICENSE.txt'), [
  ['@dooboostore/core, core-web, simple-web-component, simple-web-component-library', join(packages, 'LICENSE.md')], ['reflect-metadata', join(here, 'node_modules/reflect-metadata/LICENSE')],
].map(([name, file]) => `${name}\n\n${readFileSync(file, 'utf8').trim()}\n`).join('\n---\n\n'));

// tests/web/test_built.py works these out again without Node
const sha = (...parts) => parts.reduce((hash, part) => hash.update(part), createHash('sha256')).digest('hex');
const sources = readdirSync(join(here, 'src'), { recursive: true }).map((f) => f.replaceAll('\\', '/')).filter((f) => f.endsWith('.ts')).sort();
const git = (...args) => execFileSync('git', ['-C', packages, ...args], { encoding: 'utf8' }).trim();
writeFileSync(join(out, 'parts.build.json'), JSON.stringify({
  packages: git('rev-parse', 'HEAD') + (git('status', '--porcelain') ? '+changes' : ''),
  source: sha(...sources.flatMap((f) => [f + '\n', readFileSync(join(here, 'src', f))])),
  bundle: sha(readFileSync(join(out, 'parts.js'))),
}, null, 2) + '\n');
