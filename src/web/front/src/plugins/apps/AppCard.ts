// <srf-viz-app-card>: one App: its name, where it listens and connects, when it was last heard, each connection with its delay, rate, queue, drops and the last minute, and the switches (target, ★, 2D / 3D, draw)
import { elementDefine, eventChangeDelegateLight, eventClick, eventClickDelegateLight, onConnectedAfter, onConnectedBody, query } from '@dooboostore/simple-web-component';
import { elementOf } from '../../plugin-parts/util.ts';
import { say, t } from '../../utils/i18n.ts';
import type { AppInfo, Link } from './AppInfo.ts';
import type { SceneMode } from './AppsHost.ts';
import { AppsModel, type LinkRecord } from './AppsModel.ts';
import { filterOf, human, ms, serversOf } from './text.ts';

const RTT_BAD_MS = 100;

export interface AppState {
  info: AppInfo;
  /** when it was heard, ms of Date.now() */
  at: number;
  live: boolean;
  /** 'self': it is this viewer, whose clock the others are compared with */
  clock?: 'self' | NonNullable<AppInfo['clocks']>[number];
  links: { link: Link; peer: string; records: LinkRecord[] }[];
  label: string;
  selected: boolean;
  /** this viewer has messages of it: it can be a target */
  pickable: boolean;
  target: boolean;
  reference: boolean;
  drawn: boolean;
}

/** What the card asks of <srf-viz-apps> */
export interface AppCardPage {
  select(): void;
  target(on: boolean): void;
  reference(): void;
  open(mode: SceneMode): void;
  draw(on: boolean): void;
}

export interface AppCard extends HTMLElement {
  page: AppCardPage;
  show(app: AppState): void;
}

export default (w: Window) => {
  const tagName = 'srf-viz-app-card';
  if (w.customElements.get(tagName)) return tagName;
  const element = elementOf(w.document);

  @elementDefine(tagName, { window: w })
  class AppCardImpl extends w.HTMLElement implements AppCard {
    page!: AppCardPage;
    private app?: AppState;
    @query('.dot') private dot!: HTMLElement;
    @query('.title') private name!: HTMLElement;
    @query('.head > .target') private mark!: HTMLElement;
    @query('.meta') private meta!: HTMLElement;
    @query('.last') private last!: HTMLElement;
    @query('.clock') private clock!: HTMLElement;
    @query('.links') private links!: HTMLElement;
    @query('.actions') private actions!: HTMLElement;
    @query('.is-target') private isTarget!: HTMLInputElement;
    @query('.star') private star!: HTMLButtonElement;
    @query('.is-drawn') private isDrawn!: HTMLInputElement;

    @onConnectedBody
    render() {
      return `
        <div class="head"><span class="dot"></span><span class="title"></span><span class="target"></span></div>
        <div class="meta"></div>
        <div class="heard last"></div>
        <div class="heard clock"></div>
        <div class="links"></div>
        <div class="actions">
          <label class="for-target"><input type="checkbox" class="is-target">${t('srf-viz.apps.target')}</label>
          <button type="button" class="star"></button>
          <button type="button" class="open" data-mode="map">2D</button>
          <button type="button" class="open" data-mode="3d">3D</button>
          <label class="for-drawn"><input type="checkbox" class="is-drawn">${t('srf-viz.apps.draw')}</label>
        </div>
      `;
    }

    @onConnectedAfter
    hints() {
      const hint = (part: string, text: SrfViz.Said) => say(this.querySelector<HTMLElement>(part)!, text, 'title');
      hint('.for-target', t('srf-viz.apps.target_receives_teleop_stop_slam'));
      hint('.star', t('srf-viz.apps.reference_view_follow_goals_and'));
      hint('.open[data-mode=map]', t('srf-viz.apps.make_this_app_the_reference'));
      hint('.open[data-mode="3d"]', t('srf-viz.apps.make_this_app_the_reference_2'));
      hint('.for-drawn', t('srf-viz.apps.draw_this_app_in_2d'));
    }

    show(app: AppState) {
      this.app = app;
      this.draw();
    }

    /** also when it was shown before there was a body */
    @onConnectedAfter
    draw() {
      const { app } = this;
      if (!app || !this.firstElementChild) return;
      const { info, at, live, label, selected, pickable, target, reference, drawn } = app, age = Date.now() - at;
      // silent: it fades from 1 to 0.25 and goes after FORGET_MS
      this.style.opacity = live ? '1' : String(Math.max(0.25, 1 - ((age - AppsModel.STALE_MS) / (AppsModel.FORGET_MS - AppsModel.STALE_MS)) * 0.75));
      this.classList.toggle('stale', !live);
      this.classList.toggle('selected', selected);
      this.classList.toggle('target', target);
      this.dot.className = `dot ${live ? 'live' : 'gone'}`;
      say(this.name, label);
      this.mark.hidden = !target;
      say(this.mark, reference ? t('srf-viz.apps.reference_target') : t('srf-viz.common.target'));
      say(this.meta, t((tr) => [
        info.listen ? tr('srf-viz.apps.listens_on', info.listen) : tr('srf-viz.common.does_not_listen'),
        serversOf(info) ? tr('srf-viz.common.connects_to', serversOf(info)) : '',
        info.authenticated ? tr('srf-viz.common.checks_keys') : tr('srf-viz.common.open_to_anyone'),
        `v${info.protocol}`,
        info.relay?.enabled ? tr('srf-viz.common.relays', filterOf(info.relay) || tr('srf-viz.common.all')) : tr('srf-viz.common.no_relay'),
      ].filter(Boolean).join(' · ')));
      this.last.classList.toggle('apps-bad', !live);
      say(this.last, t('srf-viz.common.last_heard', t((tr) =>
        `${age < 1000 ? tr('srf-viz.common.just_now') : tr('srf-viz.common.s_ago_2', (age / 1000).toFixed(age < 10000 ? 1 : 0))} (${new Date(at).toLocaleTimeString(w.document.documentElement.lang)})`)));
      this.drawClock(app.clock);
      this.links.replaceChildren(...(app.links.length ? app.links.map((link) => this.link(link)) : [element('div', 'muted', t('srf-viz.common.no_connections'))]));
      this.actions.hidden = !pickable;
      this.isTarget.checked = target;
      this.isDrawn.checked = drawn;
      say(this.star, reference ? t('srf-viz.apps.reference') : t('srf-viz.apps.make_reference_2'));
    }

    private drawClock(clock: AppState['clock']) {
      const known = clock && clock !== 'self' ? clock : undefined;
      this.clock.classList.toggle('apps-bad', Boolean(known?.off));
      say(this.clock, clock === 'self' ? t('srf-viz.common.clock_reference_this_viz') : known
        ? t((tr) => tr('srf-viz.common.clock', known.simulated ? tr('srf-viz.common.simulated_time') : known.text) + (known.off ? ' · ' + tr('srf-viz.common.the_clock_is_off_set') : ''))
        : t('srf-viz.common.clock_unknown'));
    }

    private link({ link, peer, records }: AppState['links'][number]) {
      const row = element('div', 'link'), stats = element('span', 'stats');
      const dropping = records.length > 1 && records[records.length - 1].dropped > records[0].dropped;
      stats.append(element('span', link.rtt_ms >= RTT_BAD_MS ? 'apps-bad' : '', ms(link.rtt_ms)), this.minute(records.map((one) => one.rtt), 'var(--warn)'),
        element('span', '', `↑${human(link.tx_rate)}/s ↓${human(link.rx_rate)}/s`), this.minute(records.map((one) => one.rx + one.tx), 'var(--blue)'),
        element('span', '', t('srf-viz.apps.queue_2', link.queued, human(link.queued_bytes))), element('span', dropping ? 'apps-bad' : '', t('srf-viz.apps.dropped_2', link.dropped)));
      row.append(element('span', 'peer', `${link.dir === 'out' ? '→' : '←'} ${peer}`), stats);
      return row;
    }

    /** a small line of the last minute */
    private minute(values: number[], color: string) {
      const make = <K extends keyof SVGElementTagNameMap>(tag: K, attributes: Record<string, string>) => {
        const node = w.document.createElementNS('http://www.w3.org/2000/svg', tag);
        for (const [name, value] of Object.entries(attributes)) node.setAttribute(name, value);
        return node;
      };
      const svg = make('svg', { width: '60', height: '16' }), known = values.filter((value) => value >= 0), max = Math.max(...known, 1e-9);
      if (known.length > 1) svg.append(make('polyline', { points: known.map((value, i) => `${(i / (known.length - 1)) * 58 + 1},${15 - (value / max) * 14}`).join(' '), fill: 'none', stroke: color, 'stroke-width': '1.2' }));
      return svg;
    }

    /** anywhere but the switches */
    @eventClick
    onCard(event: Event) { if (!(event.target as Element).closest('.actions')) this.page.select(); }

    @eventChangeDelegateLight('.is-target')
    onTarget() { this.page.target(this.isTarget.checked); }

    @eventClickDelegateLight('.star')
    onStar() { this.page.reference(); }

    @eventClickDelegateLight('.open')
    onOpen(event: Event) { this.page.open((event.target as HTMLElement).closest<HTMLElement>('.open')!.dataset.mode as SceneMode); }

    @eventChangeDelegateLight('.is-drawn')
    onDrawn() { this.page.draw(this.isDrawn.checked); }
  }

  return tagName;
};
