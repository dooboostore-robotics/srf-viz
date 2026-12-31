// <srf-viz-panel-route>: the first line of a panel, where its commands go: "→ ★ robot1" (the reference only) or "→ ★ robot1 +1" (all targets)
import { Inject } from '@dooboostore/simple-boot';
import { elementDefine, onConnectedAfter, onConnectedBefore, setInterval } from '@dooboostore/simple-web-component';
import { AppService } from '../services/AppService.ts';
import { TargetService } from '../services/TargetService.ts';
import { say, t, type Said } from '../utils/i18n.ts';

export interface PanelRoute extends HTMLElement {
  /** all: the commands go to every target. note: after it */
  show(all: boolean, note: Said): void;
}

export default (w: Window) => {
  const tagName = 'srf-viz-panel-route';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class PanelRouteImpl extends w.HTMLElement implements PanelRoute {
    private targets?: TargetService;  // not there yet when show() comes right after append()
    private apps!: AppService;
    private all = false;
    private note: Said = '';

    @onConnectedBefore
    take(@Inject({ symbol: TargetService.SYMBOL }) targets: TargetService, @Inject({ symbol: AppService.SYMBOL }) apps: AppService) {
      this.targets = targets;
      this.apps = apps;
      targets.changes.subscribe(() => this.refresh());
    }

    show(all: boolean, note: Said) {
      this.all = all;
      this.note = note;
      this.refresh();
    }

    @onConnectedAfter
    @setInterval(1000)  // the name of an App gets its number when a second one of that name comes
    refresh() {
      const { targets, apps, all, note } = this, reference = targets?.reference();
      this.hidden = !reference;
      if (!targets || !reference) return;
      const origins = targets.origins(), several = origins.length > 1;
      say(this, all
        ? t((tr) => `→ ${targets.text()}${several ? ` ${tr('srf-viz.common.all_targets')}` : ''}${note ? ` · ${tr(note)}` : ''}`)
        : t((tr) => `→ ★ ${apps.label(reference)}${several ? ` ${tr('srf-viz.viewer.reference_only')}` : ''}`));
      this.title = origins.map((origin) => apps.label(origin)).join(', ');
    }
  }

  return tagName;
};
