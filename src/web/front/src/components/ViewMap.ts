// <srf-viz-view-map>: the box at the bottom right of 2D and 3D: what the plugins put there (host.addSceneControl), for all the Apps together. Seen once there is an App
import { Inject } from '@dooboostore/simple-boot';
import { elementDefine, onConnectedAfter, onConnectedBefore } from '@dooboostore/simple-web-component';
import { AppService } from '../services/AppService.ts';
import { ViewService } from '../services/ViewService.ts';

export interface ViewMap extends HTMLElement {
  add(control: HTMLElement): void;
}

export default (w: Window) => {
  const tagName = 'srf-viz-view-map';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class ViewMapImpl extends w.HTMLElement implements ViewMap {
    private apps!: AppService;
    private views!: ViewService;

    @onConnectedBefore
    take(@Inject({ symbol: AppService.SYMBOL }) apps: AppService, @Inject({ symbol: ViewService.SYMBOL }) views: ViewService) {
      this.apps = apps;
      this.views = views;
    }

    @onConnectedAfter
    start() {
      this.views.activated.subscribe(() => this.refresh());
      this.apps.added.subscribe(() => this.refresh());
      this.apps.cleared.subscribe(() => this.refresh());
    }

    add(control: HTMLElement) {
      this.append(control);
      this.refresh();
    }

    private refresh() { this.hidden = !this.views.active()?.drawsApps || !this.apps.size() || !this.childElementCount; }
  }

  return tagName;
};
