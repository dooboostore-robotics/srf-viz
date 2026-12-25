import { elementDefine, innerHtmlLight, subscribeSwcAppRouteChange } from '@dooboostore/simple-web-component';
import ViewerPageFactory from './viewer/index.ts';

export const rootRouterFactory = (w: Window) => {
  const tagName = 'srf-root-router';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class RootRouter extends w.HTMLElement {
    // once: what is chosen in the page changes only the query, and the page must stay
    @subscribeSwcAppRouteChange({ path: ['', '/', '/index.html'], on: 'enter' })
    @innerHtmlLight
    viewerPage() {
      return '<srf-viewer-page></srf-viewer-page>';
    }
  }

  return tagName;
};

export const pageFactories = [rootRouterFactory, ViewerPageFactory];
