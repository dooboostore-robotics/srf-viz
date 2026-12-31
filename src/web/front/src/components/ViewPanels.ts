// <srf-viz-view-panels>: the places of the views in the middle, one on top of the other. Only the one that is looked at is seen (style.css)
import { Inject } from '@dooboostore/simple-boot';
import { createElement, elementDefine, onConnectedBefore } from '@dooboostore/simple-web-component';
import { ViewService } from '../services/ViewService.ts';

const SCENES = { map: 'srf-viz-map-scene', '3d': 'srf-viz-orbit-scene' };

export default (w: Window) => {
  const tagName = 'srf-viz-view-panels';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class ViewPanels extends w.HTMLElement {
    private views!: ViewService;

    @onConnectedBefore
    take(@Inject({ symbol: ViewService.SYMBOL }) views: ViewService) {
      this.views = views;
      views.changes.subscribe(() => this.place());
    }

    private place() {
      const views = this.views.all(), active = this.views.active();
      for (const panel of [...this.children]) if (!views.some((view) => view.panel === panel)) panel.remove();
      for (const view of views) {
        if (!view.panel) {
          this.append(view.panel = createElement<HTMLElement>(w, 'div', { attrs: { class: 'view-panel' } }));
          if (view.scene) view.panel.append(createElement(w, SCENES[view.scene], { property: { view } }));
        }
        view.panel.classList.toggle('active', view === active);
      }
    }
  }

  return tagName;
};
