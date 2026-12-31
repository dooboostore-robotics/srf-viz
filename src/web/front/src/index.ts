import type { SwcAppInterface } from '@dooboostore/simple-web-component';
import { repositoryFactories } from './repositories/index.ts';
import { serviceFactories } from './services/index.ts';
import { pageFactories } from './pages/index.ts';
import { componentFactories } from './components/index.ts';
import { LanguageService } from './services/LanguageService.ts';
import defineVizAppBody from './VizAppBody.ts';

const w = window;

// A module runs when the page is read, so there is no DOMContentLoaded to wait for (it may be over)
const container = Symbol('container');
[...repositoryFactories, ...serviceFactories].forEach((define) => define(container));

await defineVizAppBody(w);

const appElement = w.document.querySelector('#app') as SwcAppInterface;
if (typeof appElement.connect === 'function') {
  await appElement.connect({
    routeType: 'path',
    container,
    window: w,
    // an element writes its texts as soon as it is defined: first the texts
    onEngineStarted: async (simpleApplication) => {
      await simpleApplication.sim<LanguageService>(LanguageService.SYMBOL)!.load();
      [...pageFactories, ...componentFactories].forEach((define) => define(w));
    },
    onChildrenConnectedDone: () => { void import('./utils/viewer.js'); },  // runs once: it needs every element of the page
  });
} else {
  console.error('[Root] Failed to initialize SWC App: appElement.connect is not a function.');
}
