import { repositoryFactories } from './repositories/index.ts';
import { serviceFactories } from './services/index.ts';
import { hostFactories } from './plugin/index.ts';
import { pageFactories } from './pages/index.ts';
import { componentFactories } from './components/index.ts';
import { AddressRepository } from './repositories/AddressRepository.ts';
import { LanguageService } from './services/LanguageService.ts';
import defineVizAppBody, { type VizAppBody } from './VizAppBody.ts';

const w = window;

// A module runs when the page is read, so there is no DOMContentLoaded to wait for (it may be over)
const container = Symbol('container');
[...repositoryFactories, ...serviceFactories, ...hostFactories].forEach((define) => define(container));

await defineVizAppBody(w);

const appElement = w.document.querySelector('#app') as VizAppBody;
if (typeof appElement.connect === 'function') {
  await appElement.connect({
    routeType: 'path',
    container,
    window: w,
    // an element reads the address and writes its texts as soon as it is defined: first these two
    onEngineStarted: async (simpleApplication) => {
      simpleApplication.sim<AddressRepository>(AddressRepository.SYMBOL)!.open();
      await simpleApplication.sim<LanguageService>(LanguageService.SYMBOL)!.load();
      [...pageFactories, ...componentFactories].forEach((define) => define(w));
    },
    onChildrenConnectedDone: () => { void appElement.start(); },
  });
} else {
  console.error('[Root] Failed to initialize SWC App: appElement.connect is not a function.');
}
