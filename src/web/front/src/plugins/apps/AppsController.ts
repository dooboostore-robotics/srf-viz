import { t } from '../../utils/i18n.ts';
import type { AppState } from './AppCard.ts';
import { originOf, type AppDetail, type AppId, type Discovered } from './AppInfo.ts';
import { SCENES, type AppsHost, type SceneMode } from './AppsHost.ts';
import type { AppsModel, HeardApp } from './AppsModel.ts';
import type { AppsPage, AppsView } from './AppsView.ts';

/** Apps 화면이 묻는 것을 하고, 보이는 동안 1 초마다 새로 그리게 한다. 상세는 apps/detail 로 받는다 */
export class AppsController implements AppsPage {
  private readonly details = new Map<string, AppDetail>();  // id → srf/apps/<id> 의 답
  private view!: AppsView;
  private selected: string | null = null;
  private self = 'viz';
  private selfId = '';  // 이 viz App 의 id: 시계 차이는 이 App 이 잰 것을 쓴다
  private stops: (() => void)[] = [];

  constructor(private readonly host: AppsHost, private readonly model: AppsModel) {}

  /** 보이는 동안 */
  start(view: AppsView) {
    this.view = view;
    const { window } = this.host, show = () => this.show();
    const timers = [
      window.setInterval(show, 1000),  // "몇 초 전" 이 흐른다
      window.setInterval(() => { if (this.selected !== null) this.refreshDetail(this.selected); }, 5000),
    ];
    const changes = [this.host.references.subscribe(show), this.host.targetChanges.subscribe(show)];
    this.stops = [...timers.map((timer) => () => window.clearInterval(timer)), ...changes.map((change) => () => change.unsubscribe())];
    if (!this.selfId) this.host.callService('apps/discover', { seconds: 0 }, { app: '' }).then((reply) => this.know(reply)).catch(() => {});  // App 이 붙어 올 이 viz 의 자리
    show();
  }
  stop() { for (const stop of this.stops.splice(0)) stop(); }

  get scenes() { return this.builtin ? [] : SCENES; }
  labelOf(app: AppId) { return this.host.appLabel(originOf(app)); }

  async find() {
    const { host } = this;
    try {
      const reply = await host.callService('apps/discover', { seconds: 1.5 }, { timeoutMs: 8000, app: '' });  // 로봇 엔진은 1 초마다 알린다
      const others = (reply?.apps || []).filter((app) => app.name !== this.self), missing = others.filter((app) => !this.model.isHeard(app.name));
      this.view.showFound(missing);
      host.toast(t('srf-viz.apps.found_on_the_network_not', others.length, missing.length));
    } catch (error) {
      host.toast(t((tr) => `${tr('srf-viz.apps.find_apps')}: ${(error as Error).message}`));
    }
  }

  async select(id: string) {
    this.selected = this.selected === id ? null : id;  // 같은 카드를 다시 누르면 닫는다 — 카드만 넓게 (대시보드)
    this.view.showDetail(this.selected === null ? null : t('srf-viz.common.loading'));
    this.show();
    if (this.selected !== null) await this.refreshDetail(id);
  }

  target(origin: string, on: boolean) { this.host.setTarget(origin, on); this.show(); }
  reference(origin: string) { this.host.setReference(origin); this.show(); }
  draw(origin: string, on: boolean) { this.host.setAppVisible(origin, on); }

  open(mode: SceneMode, origin?: string) {
    if (origin) this.host.setReference(origin);
    this.host.view(this.builtin ? mode : `${mode}@*`)?.open();
  }

  /** 코어 2D · 3D 가 있다 */
  private get builtin() { return Boolean(this.host.view('map')); }

  private know({ port = 0, self, self_id }: Discovered = {}) {
    this.self = self || this.self;
    this.selfId = self_id || '';
    this.view.showPort(port);
  }

  private show() {
    const { host, model } = this, known = new Map(host.apps().map((app) => [app.origin, app.visible !== false]));  // 이 viz 가 메시지를 받은 App (고를 수 있다)
    const apps = [...model.apps.values()].map((app) => this.stateOf(app, known)).sort((a, b) => a.label.localeCompare(b.label));
    this.view.show({ apps, silent: model.silent(), targets: host.targetsText() });
  }

  private stateOf(app: HeardApp, known: Map<string, boolean>): AppState {
    const { host, model } = this, { info, at } = app, { id, links = [] } = info, origin = originOf(info), pickable = known.has(origin);
    return {
      info, at, pickable,
      live: model.isLive(app),
      label: this.labelOf(info),
      clock: id === this.selfId ? 'self' : model.apps.get(this.selfId)?.info.clocks?.find((clock) => clock.id === id),
      links: links.map((link) => ({ link, peer: this.labelOf(model.apps.get(link.id)?.info ?? link), records: model.recordsOf(id, link) })),
      selected: id === this.selected,
      target: pickable && host.isTarget(origin),
      reference: pickable && origin === host.reference(),
      drawn: known.get(origin) ?? true,
    };
  }

  /** 다른 App 과 겹치는 것 (!) 을 가리려면 다른 App 들 것도 필요하다: 모두 다시 받는다 */
  private async refreshDetail(id: string) {
    const { details } = this;
    await Promise.all([...this.model.apps.keys()].map((app) => this.host.callService('apps/detail', { id: app }).then((detail) => details.set(app, detail)).catch(() => details.delete(app))));
    if (this.selected !== id) return;
    const info = details.get(id);
    this.view.showDetail(info ? { info, others: [...details].filter(([other]) => other !== id).map(([, other]) => other) } : t('srf-viz.common.no_answer_disconnected'));
  }
}
