// /swc.js: SWC for the page and for every plugin, one copy. The page and the libraries write '@dooboostore/simple-web-component', build.mjs makes it this address
import 'reflect-metadata';
import '@ungap/custom-elements';  // Safari has no is="". Bundled, not from a CDN: a viewer next to a robot may have no internet

export * from '@dooboostore/simple-web-component';
// what the page itself takes from the packages below SWC: from here too, else app.js carries them a second time
export { Subject, throttleTime } from '@dooboostore/core';
export { Inject, Sim } from '@dooboostore/simple-boot';
export { ClipBoardUtils, Router, StorageUtils } from '@dooboostore/core-web';
