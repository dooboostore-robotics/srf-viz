// <srf-viz-apps>: every App as a card, the Apps found on the network that are not connected here, and the details of the one that was pressed
import { createElement, elementDefine, eventClickDelegateLight, onConnectedAfter, onConnectedBody, query } from '@dooboostore/simple-web-component';
import { elementOf } from '../../plugin-parts/util.ts';
import { say, t } from '../../utils/i18n.ts';
import defineAppCard, { type AppCard, type AppState } from './AppCard.ts';
import defineAppDetail, { type AppDetailView } from './AppDetailView.ts';
import { originOf, type AppDetail, type AppId, type FoundApp } from './AppInfo.ts';
import type { SceneMode } from './AppsHost.ts';
import { AppsModel } from './AppsModel.ts';

export interface AppsState { apps: AppState[]; silent: number; targets: string }

/** What the screen asks for (AppsController) */
export interface AppsPage {
  /** the 2D / 3D maps this plugin made, with a button each: none when the core has them */
  readonly scenes: SceneMode[];
  labelOf(app: AppId): string;
  find(): Promise<void>;
  /** pressed again: closed */
  select(id: string): void;
  target(origin: string, on: boolean): void;
  reference(origin: string): void;
  /** without an App: only the tab */
  open(mode: SceneMode, origin?: string): void;
  draw(origin: string, on: boolean): void;
}

export interface AppsView extends HTMLElement {
  page: AppsPage;
  show(state: AppsState): void;
  showFound(apps: FoundApp[]): void;
  /** the port of this viewer, 0: not known (yet) */
  showPort(port: number): void;
  /** null: closed, a text instead of the details: loading, no answer */
  showDetail(detail: { info: AppDetail; others: AppDetail[] } | SrfViz.Said | null): void;
}

export default (w: Window) => {
  const tagName = 'srf-viz-apps';
  if (w.customElements.get(tagName)) return tagName;
  const element = elementOf(w.document), card = defineAppCard(w), detail = defineAppDetail(w);

  @elementDefine(tagName, { window: w })
  class AppsViewImpl extends w.HTMLElement implements AppsView {
    page!: AppsPage;
    private readonly cards = new Map<string, AppCard>();  // by id: a card stays where it is while it is pressed
    private state?: AppsState;
    private port = 0;
    @query('.apps-summary') private summary!: HTMLElement | null;
    @query('.apps-heard') private heard!: HTMLElement;
    @query('.apps-found') private found!: HTMLElement;
    @query('.apps-hint') private hint!: HTMLElement | null;
    @query('.find') private finder!: HTMLButtonElement;
    @query(detail) private detail!: AppDetailView;

    @onConnectedBody
    render() {
      return `
        <style>
          srf-viz-apps { position: absolute; inset: 0; display: grid; grid-template-columns: minmax(0, 1fr); gap: 10px; padding: 10px; overflow: hidden; color: var(--text); }
          srf-viz-apps.with-detail { grid-template-columns: minmax(0, 3fr) minmax(260px, 2fr); }
          srf-viz-apps:not(.with-detail) > srf-viz-app-detail { display: none; }
          srf-viz-apps > * { overflow: auto; background: var(--panel); border: 1px solid var(--line); border-radius: 6px; padding: 8px 10px; }
          .apps-summary { color: var(--muted); margin-bottom: 6px; }
          .apps-grid { display: grid; grid-template-columns: repeat(auto-fill, minmax(340px, 1fr)); gap: 10px; }
          .apps-card { background: var(--bg); border: 1px solid var(--line); border-radius: 6px; padding: 8px 10px; cursor: pointer; transition: opacity 0.8s, border-color 0.2s; font-size: 12px; }
          .apps-card:hover, .apps-card.selected { border-color: var(--accent); }
          .apps-card.stale { filter: grayscale(1); }
          .apps-card .head { display: flex; align-items: baseline; gap: 6px; }
          .apps-card .title { font-weight: 600; font-size: 13px; overflow-wrap: anywhere; }
          .apps-card .id { color: var(--muted); font-family: ui-monospace, monospace; }
          .apps-card .dot { width: 8px; height: 8px; border-radius: 50%; flex: none; align-self: center; }
          .apps-card .dot.live { background: var(--accent); }
          .apps-card .dot.gone { background: var(--muted); }
          .apps-card .meta, .apps-card .heard { color: var(--muted); margin-top: 3px; }
          .apps-card .links { margin-top: 6px; border-top: 1px solid var(--line); padding-top: 4px; font-family: ui-monospace, monospace; }
          .apps-card .link { padding: 2px 0; }
          .apps-card .stats { display: flex; flex-wrap: wrap; gap: 2px 8px; align-items: center; color: var(--muted); padding-left: 12px; }
          .apps-bad { color: var(--bad) !important; }
          srf-viz-app-detail h3 { margin: 10px 0 4px; font-size: 12px; color: var(--muted); font-weight: 600; }
          srf-viz-app-detail .item { font-family: ui-monospace, monospace; font-size: 12px; padding: 1px 0; overflow-wrap: anywhere; }
          srf-viz-app-detail .warn { color: var(--warn); }
          .apps-bar { display: flex; align-items: center; gap: 8px; flex-wrap: wrap; margin-bottom: 6px; }
          .apps-bar .apps-summary { margin: 0; }
          .apps-card .tag { font-size: 11px; padding: 0 5px; border: 1px solid var(--accent); border-radius: 8px; color: var(--accent); }
          .apps-card .target { color: var(--accent); font-weight: 600; }
          .apps-card.target { border-color: var(--accent); }
          .apps-card .actions { display: flex; gap: 6px; align-items: center; flex-wrap: wrap; margin-top: 6px; }
          .apps-card .actions label { display: inline-flex; gap: 4px; align-items: center; color: var(--muted); }
          .apps-found .apps-card { cursor: default; opacity: 0.6; }
          .apps-card [hidden] { display: none; }
          .apps-hint { color: var(--muted); font-size: 12px; margin-top: 10px; line-height: 1.5; }
        </style>
        <div>
          <div class="apps-bar">
            <button type="button" class="find">${t('srf-viz.apps.find_apps')}</button>
            ${this.page.scenes.map((mode) => `<button type="button" class="scene" data-mode="${mode}">${mode === '3d' ? t('srf-viz.apps.open_the_3d_map') : t('srf-viz.apps.open_the_2d_map')}</button>`).join('')}
            <div class="apps-summary"></div>
          </div>
          <div class="apps-grid apps-heard"></div>
          <div class="apps-grid apps-found"></div>
          <div class="apps-hint"></div>
        </div>
        <${detail}></${detail}>
      `;
    }

    show(state: AppsState) {
      this.state = state;
      this.draw();
    }

    /** also when it was shown before there was a body */
    @onConnectedAfter
    draw() {
      const { state, summary } = this;
      if (!state || !summary) return;
      const { apps, silent, targets } = state, ids = new Set(apps.map(({ info }) => info.id));
      say(summary, apps.length
        ? t((tr) => `${tr('srf-viz.apps.apps_targets', apps.length, targets || tr('srf-viz.common.all'))}${silent ? ' · ' + tr('srf-viz.apps.silent', silent) : ''} · ${tr('srf-viz.apps.silent_after_s_gone_after', AppsModel.STALE_MS / 1000, AppsModel.FORGET_MS / 1000)}`)
        : t('srf-viz.apps.nothing_on_srf_apps_yet'));
      for (const [id, old] of this.cards) {
        if (ids.has(id)) continue;
        old.remove();
        this.cards.delete(id);
      }
      apps.forEach((app, i) => {
        const one = this.cards.get(app.info.id) ?? this.card(app.info), at = this.heard.children[i];
        if (at !== one) this.heard.insertBefore(one, at ?? null);
        one.show(app);
      });
    }

    private card(info: AppId) {
      const { page } = this, origin = originOf(info), one = createElement<AppCard>(w, card, { attrs: { class: 'apps-card' }, property: { page: {
        select: () => page.select(info.id),
        target: (on: boolean) => page.target(origin, on),
        reference: () => page.reference(origin),
        open: (mode: SceneMode) => page.open(mode, origin),
        draw: (on: boolean) => page.draw(origin, on),
      } } });
      this.cards.set(info.id, one);
      return one;
    }

    showFound(apps: FoundApp[]) {
      this.found.replaceChildren(...apps.map(({ name, host, port, auth }) => {
        const one = element('div', 'apps-card'), head = element('div', 'head');
        head.append(element('span', 'dot gone'), element('span', 'title', name));
        one.append(head, element('div', 'meta', t((tr) => `${tr('srf-viz.apps.found_at_not_connected_to_2', `${host}:${port}`)}${auth ? ' ' + tr('srf-viz.apps.it_accepts_only_apps_in') : ''}`)));
        return one;
      }));
    }

    showPort(port: number) {
      this.port = port;
      this.drawHint();
    }

    @onConnectedAfter
    drawHint() {
      const { hint, port } = this;
      if (hint) say(hint, t((tr) => (port ? tr('srf-viz.apps.robots_connect_to_port_of', port) : tr('srf-viz.apps.this_viz_connects_to_the')) + ' ' + tr('srf-viz.apps.targets_in_the_header_is')));
    }

    showDetail(shown: Parameters<AppsView['showDetail']>[0]) {
      this.classList.toggle('with-detail', shown !== null);
      if (shown === null) return;
      this.detail.labelOf = (app) => this.page.labelOf(app);
      if (typeof shown === 'object' && 'info' in shown) this.detail.show(shown.info, shown.others);
      else this.detail.say(shown);
    }

    @eventClickDelegateLight('.find')
    async onFind() {
      const { finder } = this;
      finder.disabled = true;
      say(finder, t('srf-viz.apps.searching'));
      await this.page.find();
      finder.disabled = false;
      say(finder, t('srf-viz.apps.find_apps'));
    }

    @eventClickDelegateLight('.scene')
    onScene(event: Event) { this.page.open((event.target as HTMLElement).closest<HTMLElement>('.scene')!.dataset.mode as SceneMode); }
  }

  return tagName;
};
