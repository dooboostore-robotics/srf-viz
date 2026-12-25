import 'reflect-metadata';
import '@ungap/custom-elements';  // Safari has no is="". Bundled, not from a CDN: a viewer next to a robot may have no internet
import type { SwcAppInterface } from '@dooboostore/simple-web-component';
import { UrlUtils } from '@dooboostore/core';
import { serviceFactories } from './services/index.ts';
import { pageFactories } from './pages/index.ts';
import { componentFactories } from './components/index.ts';
import defineVizAppBody from './VizAppBody.ts';

const w = window;

// A module runs when the page is read, so there is no DOMContentLoaded to wait for (it may be over: i18n waits for the Korean table)
const container = Symbol('container');
serviceFactories.forEach((service) => service(container));

await defineVizAppBody(w);

const appElement = w.document.querySelector('#app') as SwcAppInterface;
if (typeof appElement.connect === 'function') {
  await appElement.connect({
    routeType: 'path',
    container,
    window: w,
    onStartedLazyDefineComponent: [...pageFactories, ...componentFactories],
    onChildrenConnectedDone: () => { void import('./pages/viewer/viewer.js'); },  // runs once: it needs every element of the page
  });
  // replace, not connect({ path }): that one adds a step to the history, and Back would stay on the page
  await appElement.router!.go({ path: UrlUtils.getUrlPath(w.location), replace: true });
} else {
  console.error('[Root] Failed to initialize SWC App: appElement.connect is not a function.');
}
