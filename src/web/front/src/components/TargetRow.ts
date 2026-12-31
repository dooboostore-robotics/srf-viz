// <srf-viz-target-row data-origin="name#id">: a line of the target menu: target, reference ★, connected or not, name, round trip, last heard, its E-STOP. A click elsewhere on it: this App alone
import { Inject } from '@dooboostore/simple-boot';
import { elementDefine, eventChangeDelegateLight, eventClick, onConnectedAfter, onConnectedBefore, onConnectedBody, query } from '@dooboostore/simple-web-component';
import type { App } from '../models/App.ts';
import { AppService } from '../services/AppService.ts';
import type { EStopService } from '../services/EStopService.ts';
import { TargetService } from '../services/TargetService.ts';
import { say, t } from '../utils/i18n.ts';
import type { EStop } from './EStop.ts';

export interface TargetRow extends HTMLElement {
  refresh(): void;
  press(kind: EStopService.Kind): void;
  reset(): void;
}

export default (w: Window) => {
  const tagName = 'srf-viz-target-row';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class TargetRowImpl extends w.HTMLElement implements TargetRow {
    private apps?: AppService;
    private targets!: TargetService;
    @query('input') private check!: HTMLInputElement;
    @query('.target-star') private star!: HTMLElement;
    @query('.target-dot') private dot!: HTMLElement;
    @query('.target-name') private name!: HTMLElement;
    @query('.target-rtt') private rtt!: HTMLElement;
    @query('.target-age') private age!: HTMLElement;
    @query('srf-viz-e-stop') private stop?: EStop;

    @onConnectedBefore
    take(@Inject({ symbol: AppService.SYMBOL }) apps: AppService, @Inject({ symbol: TargetService.SYMBOL }) targets: TargetService) {
      this.apps = apps;
      this.targets = targets;
    }

    @onConnectedBody
    render() {
      return `<input type="checkbox" tabindex="-1"><button type="button" class="target-star" tabindex="-1"></button><span class="target-dot"></span><span class="target-name"></span><span class="target-rtt muted"></span><span class="target-age muted"></span><srf-viz-e-stop class="e-stop" data-app="${this.apps?.get(this.origin())?.id ?? ''}"></srf-viz-e-stop>`;
    }

    @onConnectedAfter
    start() {
      say(this.check, t('srf-viz.viewer.target_receives_the_commands_space'), 'title');
      say(this.star, t('srf-viz.viewer.reference_view_follow_goals_initialpose'), 'title');
      this.refresh();
    }

    refresh() {
      const app = this.apps?.get(this.origin());
      if (!app || !this.stop) return;  // not connected yet: it comes again
      this.stop.refresh();
      const targeted = this.targets.origins().includes(app.origin), reference = app.origin === this.targets.reference(), live = app.live();
      this.check.checked = targeted;
      this.ariaSelected = String(targeted);
      this.classList.toggle('reference', reference);
      this.star.textContent = reference ? '★' : '☆';
      this.star.ariaPressed = String(reference);
      this.dot.className = `target-dot ${live ? 'on' : 'off'}`;
      this.dot.textContent = live ? '●' : '○';
      say(this.dot, live ? t('srf-viz.viewer.connected') : t('srf-viz.viewer.lost_nothing_heard_for_over'), 'title');
      this.name.textContent = this.apps!.label(app.origin);
      this.rtt.textContent = live && app.rtt !== undefined ? `${app.rtt.toFixed(0)} ms` : '';
      say(this.age, this.ageOf(app));
    }

    press(kind: EStopService.Kind) { this.stop?.press(kind); }
    reset() { this.stop?.reset(); }

    @eventChangeDelegateLight('input')
    onCheck() { this.targets.set(this.origin(), this.check.checked); }

    @eventClick
    onClick({ target }: Event) {
      if (target === this.star) this.targets.setReference(this.origin());
      else if (target !== this.check) this.targets.only(this.origin());
    }

    private origin() { return this.dataset.origin!; }

    private ageOf({ at }: App) {
      if (!at) return t('srf-viz.common.not_heard');
      const seconds = (performance.now() - at) / 1000;
      return seconds < 1 ? t('srf-viz.common.just_now') : t('srf-viz.common.s_ago_2', seconds.toFixed(seconds < 10 ? 1 : 0));
    }
  }

  return tagName;
};
