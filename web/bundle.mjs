// SWC is compiled from the sources of the packages checkout next to srf-viz: nothing is built or installed in it.
import * as esbuild from 'esbuild';
import { existsSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const here = dirname(fileURLToPath(import.meta.url));
export const packages = resolve(here, '../../dooboostore-develop/packages');

const fromSource = {
  name: 'dooboostore-from-source',
  setup(build) {
    build.onResolve({ filter: /^@dooboostore\// }, ({ path }) => {
      const [, name, ...rest] = path.split('/');
      const base = join(packages, '@dooboostore', name, 'src', ...rest);
      const file = [`${base}.ts`, join(base, 'index.ts')].find(existsSync);
      return file ? { path: file } : { errors: [{ text: `no source for ${path} in ${packages}` }] };
    });
    // i18n.js, url_state.js …: the ones that app.js and the plugins have, never a second copy in here
    build.onResolve({ filter: /\/www\/\w+\.js$/ }, ({ path }) => ({ path: '/' + path.split('/').pop(), external: true }));
    // the packages checkout has no node_modules: its only outside import comes from ours
    build.onResolve({ filter: /^reflect-metadata$/ }, () => ({ path: join(here, 'node_modules/reflect-metadata/Reflect.js') }));
  },
};

export const bundle = (entry, outfile) => esbuild.build({
  absWorkingDir: here,
  entryPoints: [entry],
  outfile,
  bundle: true, format: 'esm', target: 'es2022', minify: true, legalComments: 'none',
  tsconfigRaw: { compilerOptions: { experimentalDecorators: true, useDefineForClassFields: false } },
  plugins: [fromSource],
  logLevel: 'error',
});
