// <srf-viz-app-panels class="panel">: on the left, a panel (AppPanel) for every target
import { Inject } from '@dooboostore/simple-boot';
import { createElement, elementDefine, onConnectedAfter, onConnectedBefore, onConnectedBody, query, setInterval } from '@dooboostore/simple-web-component';
import { AppService } from '../services/AppService.ts';
import { DisplayService } from '../services/DisplayService.ts';
import { TargetService } from '../services/TargetService.ts';
import { arrange } from '../utils/children.ts';
import { makeCollapsible } from '../utils/collapsible.ts';
import { t } from '../utils/i18n.ts';
import type { AppPanel } from './AppPanel.ts';

export default (w: Window) => {
  const tagName = 'srf-viz-app-panels';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class AppPanels extends w.HTMLElement {
    private apps!: AppService;
    private displays!: DisplayService;
    private targets!: TargetService;
    @query('#app-panels') private holder?: HTMLElement;

    @onConnectedBefore
    take(@Inject({ symbol: AppService.SYMBOL }) apps: AppService, @Inject({ symbol: DisplayService.SYMBOL }) displays: DisplayService, @Inject({ symbol: TargetService.SYMBOL }) targets: TargetService) {
      this.apps = apps;
      this.displays = displays;
      this.targets = targets;
      this.hidden = true;
    }

    @onConnectedBody
    render() { return `<h2>${t('srf-viz.common.app_topics')}</h2><div id="app-panels"></div>`; }

    @onConnectedAfter
    start() {
      makeCollapsible(this);
      this.targets.changes.subscribe(() => this.refresh());
      this.targets.references.subscribe(() => this.refresh());
      this.displays.changes.subscribe(() => this.refresh());
      this.apps.added.subscribe(() => this.refresh());
      this.apps.cleared.subscribe(() => this.refresh());
      this.apps.introduced.subscribe(() => this.refresh());
      this.apps.redrawn.subscribe(() => this.refresh());
    }

    /** the timer: whether an App is still heard, and the rates */
    @setInterval(1000)
    refresh() {
      if (!this.holder) return;
      const origins = this.targets.origins();
      this.hidden = !origins.length;
      for (const panel of arrange<AppPanel>(this.holder, origins, ({ dataset }) => dataset.origin, (origin) => createElement<AppPanel>(w, 'srf-viz-app-panel', { attrs: { 'data-origin': origin } }))) panel.refresh();
    }
  }

  return tagName;
};
