import { button, elementOf } from '../../plugin-parts/util.ts';
import { say, t } from '../../utils/i18n.ts';
import { originOf, type AppDetail, type AppId, type AppInfo, type Discovered, type Link } from './AppInfo.ts';
import { SCENES, type AppsHost, type SceneMode } from './AppsHost.ts';
import { AppsModel, type HeardApp } from './AppsModel.ts';

const RTT_BAD_MS = 100;
const SHARED = new Set(['rosout', 'diagnostics', 'parameter_events', 'srf/apps']);  // 원래 App 마다 낸다

const STYLE = `
.apps-view { position: absolute; inset: 0; display: grid; grid-template-columns: minmax(0, 1fr); gap: 10px; padding: 10px; overflow: hidden; color: var(--text); }
.apps-view.with-detail { grid-template-columns: minmax(0, 3fr) minmax(260px, 2fr); }
.apps-view:not(.with-detail) > .apps-detail { display: none; }
.apps-view > div { overflow: auto; background: var(--panel); border: 1px solid var(--line); border-radius: 6px; padding: 8px 10px; }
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
.apps-detail h3 { margin: 10px 0 4px; font-size: 12px; color: var(--muted); font-weight: 600; }
.apps-detail .item { font-family: ui-monospace, monospace; font-size: 12px; padding: 1px 0; overflow-wrap: anywhere; }
.apps-detail .warn { color: var(--warn); }
.apps-bar { display: flex; align-items: center; gap: 8px; flex-wrap: wrap; margin-bottom: 6px; }
.apps-bar .apps-summary { margin: 0; }
.apps-card .tag { font-size: 11px; padding: 0 5px; border: 1px solid var(--accent); border-radius: 8px; color: var(--accent); }
.apps-card .target { color: var(--accent); font-weight: 600; }
.apps-card.target { border-color: var(--accent); }
.apps-card .actions { display: flex; gap: 6px; align-items: center; flex-wrap: wrap; margin-top: 6px; }
.apps-card .actions label { display: inline-flex; gap: 4px; align-items: center; color: var(--muted); }
.apps-found .apps-card { cursor: default; opacity: 0.6; }
.apps-hint { color: var(--muted); font-size: 12px; margin-top: 10px; line-height: 1.5; }
`;

// 붙어 가는 서버들 · 중계의 거르기를 글로 (srf-engine 의 net::server_text · relay_filter_text 와 같은 꼴)
const serversOf = (info: AppInfo) => (info.servers ?? []).filter((server) => server.connect).map((server) =>
  (server.name === server.address ? server.address : `${server.name} ${server.address}`) + (server.at && server.at !== server.address ? ` → ${server.at}` : '') +
  (server.fallback ? ` (${server.fallback.servers.join(', ')})` : '')).join(', ');
const filterOf = ({ filter }: NonNullable<AppInfo['relay']>) => [...filter.apps, ...(filter.servers === true ? ['servers'] : filter.servers.map((name) => `server ${name}`))].join(', ');

const human = (bytes: number) => {
  const units = ['B', 'K', 'M', 'G'];
  let value = Number(bytes) || 0;
  let unit = 0;
  while (value >= 1024 && unit < units.length - 1) { value /= 1024; unit += 1; }
  return unit ? `${value.toFixed(1)}${units[unit]}` : `${Math.round(value)}${units[unit]}`;
};
const ms = (value?: number) => (value === undefined || value < 0 ? 'rtt -' : value < 10 ? `${value.toFixed(1)}ms` : `${Math.round(value)}ms`);

// 최근 값들의 작은 선 그래프 (SVG)
function spark(document: Document, values: number[], color: string) {
  const svg = document.createElementNS('http://www.w3.org/2000/svg', 'svg');
  svg.setAttribute('width', '60');
  svg.setAttribute('height', '16');
  const points = values.filter((value) => value >= 0);
  if (points.length > 1) {
    const max = Math.max(...points, 1e-9);
    const line = document.createElementNS('http://www.w3.org/2000/svg', 'polyline');
    line.setAttribute('points', points.map((value, index) => `${(index / (points.length - 1)) * 58 + 1},${15 - (value / max) * 14}`).join(' '));
    line.setAttribute('fill', 'none');
    line.setAttribute('stroke', color);
    line.setAttribute('stroke-width', '1.2');
    svg.append(line);
  }
  return svg;
}

/**
 * 카드 하나 = App 하나: "이름#id" · 포트 · 붙는 곳 · 마지막 수신 · 연결마다 왕복 지연 · 속도 · 큐 · 버림 · 1 분 추이, 대상으로 · ★ 기준 · 2D / 3D 열기 · 그리기 켜고 끄기.
 * App 을 누르면 apps/detail 로 내는 토픽 · 구독 · 서비스를 본다. 여러 App 이 같이 내는 토픽 · 주인이 둘 이상인 서비스는 ! (같은 App 을 두 번 띄운 실수).
 * App 찾기 = 같은 네트워크의 비콘 중 이 viz 에 안 붙은 App
 */
export class AppsView {
  readonly root: HTMLElement;
  private readonly element: ReturnType<typeof elementOf>;
  private readonly summary: HTMLElement;
  private readonly grid: HTMLElement;
  private readonly found: HTMLElement;
  private readonly hint: HTMLElement;
  private readonly detail: HTMLElement;
  private readonly findButton: HTMLButtonElement;
  private readonly cards = new Map<string, HTMLElement>();  // id → 카드 (다시 그려도 자리 · 누른 상태가 그대로)
  private readonly details = new Map<string, AppDetail>();  // id → srf/apps/<id> 의 답
  private selected: string | null = null;
  private pressing = false;  // 누르는 동안 다시 그리지 않는다 (버튼이 바뀌어 누름이 사라지지 않게)
  private self = 'viz';
  private selfId = '';  // 이 viz App 의 id: 시계 차이는 이 App 이 잰 것을 쓴다
  private stops: (() => void)[] = [];

  constructor(private readonly host: AppsHost, private readonly model: AppsModel) {
    const { window } = host, element = this.element = elementOf(window.document);
    const style = element('style');
    style.textContent = STYLE;
    window.document.head.append(style);
    this.root = element('div', 'apps-view');
    const left = element('div'), bar = element('div', 'apps-bar');
    this.summary = element('div', 'apps-summary');
    this.grid = element('div', 'apps-grid');
    this.found = element('div', 'apps-grid apps-found');  // App 찾기: 네트워크에 있는데 이 viz 에 안 붙은 App
    this.hint = element('div', 'apps-hint');
    this.detail = element('div', 'apps-detail');
    left.append(bar, this.grid, this.found, this.hint);
    this.root.append(left, this.detail);
    this.findButton = button(bar, t('srf-viz.apps.find_apps'), () => this.find());
    if (!this.builtin) for (const mode of SCENES) button(bar, mode === '3d' ? t('srf-viz.apps.open_the_3d_map') : t('srf-viz.apps.open_the_2d_map'), () => this.scene(mode)?.open());
    bar.append(this.summary);
    this.grid.addEventListener('pointerdown', () => { this.pressing = true; });
    window.addEventListener('pointerup', () => { this.pressing = false; });
    // 안내: App 이 붙어 올 이 viz 의 자리는 게이트웨이가 알려 준다
    this.showHint();
    host.rpc('apps/discover', { seconds: 0 }).then((reply) => this.know(reply)).catch(() => {});
    this.drawDetail();
  }

  /** 보이는 동안 */
  start() {
    const { window } = this.host, draw = () => this.draw();
    const timers = [
      window.setInterval(draw, 1000),  // 메시지마다 다시 그리면 누르기 어렵다 · "몇 초 전" 이 흐른다
      window.setInterval(() => { if (this.selected !== null) this.refreshDetail(this.selected); }, 5000),
    ];
    const changes = [this.host.references.subscribe(draw), this.host.targetChanges.subscribe(draw)];
    this.stops = [...timers.map((timer) => () => window.clearInterval(timer)), ...changes.map((change) => () => change.unsubscribe())];
    draw();
  }
  stop() { for (const stop of this.stops.splice(0)) stop(); }

  /** 코어 2D · 3D 가 있다 */
  private get builtin() { return Boolean(this.host.view('map')); }
  private scene(mode: SceneMode) { return this.host.view(this.builtin ? mode : `${mode}@*`); }
  /** 그 App 을 기준 ★ (대상에도) 으로 하고 맵 탭을 연다 */
  private openScene(origin: string, mode: SceneMode) {
    this.host.setReference(origin);
    this.scene(mode)?.open();
  }
  private short(info: AppId) { return this.host.appLabel(originOf(info)); }

  private know({ port = 0, self, self_id }: Discovered = {}) {
    this.self = self || this.self;
    this.selfId = self_id || '';
    this.showHint(port);
  }
  private showHint(port = 0) {
    say(this.hint, t((tr) => (port ? tr('srf-viz.apps.robots_connect_to_port_of', port) : tr('srf-viz.apps.this_viz_connects_to_the')) + ' ' + tr('srf-viz.apps.targets_in_the_header_is')));
  }

  private async find() {
    const { host, findButton } = this;
    findButton.disabled = true;
    say(findButton, t('srf-viz.apps.searching'));
    try {
      const reply = await host.rpc('apps/discover', { seconds: 1.5 }, 8000);  // 로봇 엔진은 1 초마다 알린다
      const others = (reply?.apps || []).filter((app) => app.name !== this.self), missing = others.filter((app) => !this.model.isHeard(app.name));
      this.found.replaceChildren(...missing.map((app) => this.foundCard(app)));
      host.toast(t('srf-viz.apps.found_on_the_network_not', others.length, missing.length));
    } catch (error) {
      host.toast(t((tr) => `${tr('srf-viz.apps.find_apps')}: ${(error as Error).message}`));
    } finally {
      findButton.disabled = false;
      say(findButton, t('srf-viz.apps.find_apps'));
    }
  }
  private foundCard({ name, host, port, auth }: NonNullable<Discovered['apps']>[number]) {
    const { element } = this, card = element('div', 'apps-card'), head = element('div', 'head');
    head.append(element('span', 'dot gone'), element('span', 'title', name));
    card.append(head, element('div', 'meta', t((tr) => `${tr('srf-viz.apps.found_at_not_connected_to_2', `${host}:${port}`)}${auth ? ' ' + tr('srf-viz.apps.it_accepts_only_apps_in') : ''}`)));
    return card;
  }

  private draw() {
    if (this.pressing) return;
    const { host, model } = this, { apps } = model, silent = model.silent();
    for (const [id, card] of this.cards) {
      if (apps.has(id)) continue;
      card.remove();
      this.cards.delete(id);
    }
    say(this.summary, apps.size
      ? t((tr) => `${tr('srf-viz.apps.apps_targets', apps.size, host.targetsText() || tr('srf-viz.common.all'))}${silent ? ' · ' + tr('srf-viz.apps.silent', silent) : ''} · ${tr('srf-viz.apps.silent_after_s_gone_after', AppsModel.STALE_MS / 1000, AppsModel.FORGET_MS / 1000)}`)
      : t('srf-viz.apps.nothing_on_srf_apps_yet'));
    const known = new Set(host.apps().map(({ origin }) => origin));  // 이 viz 가 메시지를 받은 App (고를 수 있다)
    for (const app of [...apps.values()].sort((a, b) => this.short(a.info).localeCompare(this.short(b.info)))) this.drawCard(app, known.has(originOf(app.info)));
  }

  private drawCard(app: HeardApp, pickable: boolean) {
    const { element, host, model } = this, { info, at } = app, { id } = info, age = Date.now() - at, live = model.isLive(app), origin = originOf(info);
    const target = pickable && host.isTarget(origin), reference = pickable && origin === host.reference();
    let card = this.cards.get(id);
    if (!card) {
      card = element('div', 'apps-card');
      card.addEventListener('click', () => this.select(id));
      this.cards.set(id, card);
    }
    this.grid.append(card);  // 정렬 순서대로 (이미 있으면 옮기기만)
    // 멈춘 뒤 흐려진다: 1 → 0.25 (FORGET_MS 에 사라진다)
    card.style.opacity = live ? '1' : String(Math.max(0.25, 1 - ((age - AppsModel.STALE_MS) / (AppsModel.FORGET_MS - AppsModel.STALE_MS)) * 0.75));
    card.classList.toggle('stale', !live);
    card.classList.toggle('selected', id === this.selected);
    card.classList.toggle('target', target);
    const head = element('div', 'head');
    head.append(element('span', `dot ${live ? 'live' : 'gone'}`), element('span', 'title', this.short(info)));
    if (target) head.append(element('span', 'target', reference ? t('srf-viz.apps.reference_target') : t('srf-viz.common.target')));
    const heard = element('div', live ? 'heard' : 'heard apps-bad', t('srf-viz.common.last_heard', t((tr) =>
      `${age < 1000 ? tr('srf-viz.common.just_now') : tr('srf-viz.common.s_ago_2', (age / 1000).toFixed(age < 10000 ? 1 : 0))} (${new Date(at).toLocaleTimeString(host.window.document.documentElement.lang)})`)));
    card.replaceChildren(head, this.meta(info), heard, this.clock(id), this.links(info));
    if (pickable) card.append(this.actions(origin, target, reference));
  }
  private meta(info: AppInfo) {
    return this.element('div', 'meta', t((tr) => [
      info.listen ? tr('srf-viz.apps.listens_on', info.listen) : tr('srf-viz.common.does_not_listen'),
      serversOf(info) ? tr('srf-viz.common.connects_to', serversOf(info)) : '',
      info.authenticated ? tr('srf-viz.common.checks_keys') : tr('srf-viz.common.open_to_anyone'),
      `v${info.protocol}`,
      info.relay?.enabled ? tr('srf-viz.common.relays', filterOf(info.relay) || tr('srf-viz.common.all')) : tr('srf-viz.common.no_relay'),
    ].filter(Boolean).join(' · ')));
  }
  /** 그 App 의 시계 − 이 viz 의 시계 (이 viz 의 srf/apps 에 실려 온다, 문턱도 그쪽이 정한다) */
  private clock(id: string) {
    const clock = this.model.apps.get(this.selfId)?.info.clocks?.find((entry) => entry.id === id);
    return this.element('div', clock?.off ? 'heard apps-bad' : 'heard',
      id === this.selfId ? t('srf-viz.common.clock_reference_this_viz') : clock ? t((tr) => tr('srf-viz.common.clock', clock.simulated ? tr('srf-viz.common.simulated_time') : clock.text) + (clock.off ? ' · ' + tr('srf-viz.common.the_clock_is_off_set') : '')) : t('srf-viz.common.clock_unknown'));
  }
  private links({ id, links = [] }: AppInfo) {
    const { element } = this, box = element('div', 'links');
    for (const link of links) {
      const other = this.model.apps.get(link.id)?.info ?? link, line = element('div', 'link');
      line.append(element('span', 'peer', `${link.dir === 'out' ? '→' : '←'} ${this.short(other)}`), this.linkStats(id, link));
      box.append(line);
    }
    if (!links.length) box.append(element('div', 'muted', t('srf-viz.common.no_connections')));
    return box;
  }
  private linkStats(id: string, link: Link) {
    const { element } = this, { document } = this.host.window, list = this.model.recordsOf(id, link), stats = element('span', 'stats');
    const dropping = list.length > 1 && list[list.length - 1].dropped > list[0].dropped;
    stats.append(element('span', link.rtt_ms >= RTT_BAD_MS ? 'apps-bad' : '', ms(link.rtt_ms)), spark(document, list.map((entry) => entry.rtt), 'var(--warn)'),
      element('span', '', `↑${human(link.tx_rate)}/s ↓${human(link.rx_rate)}/s`), spark(document, list.map((entry) => entry.rx + entry.tx), 'var(--blue)'),
      element('span', '', t('srf-viz.apps.queue_2', link.queued, human(link.queued_bytes))), element('span', dropping ? 'apps-bad' : '', t('srf-viz.apps.dropped_2', link.dropped)));
    return stats;
  }
  /** 대상 · 2D / 3D · 그리기. 헤더의 대상 고르기와 같은 값: ☑ 대상 (명령을 같이 받음) · ★ 기준 (화면 · 목표 · initialpose) */
  private actions(origin: string, target: boolean, reference: boolean) {
    const { host } = this, actions = this.element('div', 'actions');
    actions.addEventListener('click', (event) => event.stopPropagation());  // 누르면 상세가 열리지 않게
    actions.append(this.check(t('srf-viz.apps.target'), t('srf-viz.apps.target_receives_teleop_stop_slam'), target, (on) => { host.setTarget(origin, on); this.draw(); }));
    const star = button(actions, reference ? t('srf-viz.apps.reference') : t('srf-viz.apps.make_reference_2'), () => { host.setReference(origin); this.draw(); });
    say(star, t('srf-viz.apps.reference_view_follow_goals_and'), 'title');
    say(button(actions, '2D', () => this.openScene(origin, 'map')), t('srf-viz.apps.make_this_app_the_reference'), 'title');
    say(button(actions, '3D', () => this.openScene(origin, '3d')), t('srf-viz.apps.make_this_app_the_reference_2'), 'title');
    const visible = host.apps().find((app) => app.origin === origin)?.visible !== false;
    actions.append(this.check(t('srf-viz.apps.draw'), t('srf-viz.apps.draw_this_app_in_2d'), visible, (on) => host.setAppVisible(origin, on)));
    return actions;
  }
  private check(text: SrfViz.Said, title: SrfViz.Said, on: boolean, change: (on: boolean) => void) {
    const { element } = this, label = element('label'), box = element('input');
    box.type = 'checkbox';
    box.checked = on;
    box.addEventListener('change', () => change(box.checked));
    say(label, title, 'title');
    label.append(box, say(element('span'), text));
    return label;
  }

  /** 누른 App 의 자세한 몫. ! 를 가리려면 다른 App 들 것도 필요하다 — 고를 때마다 모두 다시 받는다 */
  private async select(id: string) {
    this.selected = this.selected === id ? null : id;  // 같은 카드를 다시 누르면 닫는다 — 카드만 넓게 (대시보드)
    this.root.classList.toggle('with-detail', this.selected !== null);
    this.draw();
    if (this.selected === null) return;
    this.detail.replaceChildren(this.element('div', 'apps-summary', t('srf-viz.common.loading')));
    await this.refreshDetail(id);
  }
  private async refreshDetail(id: string) {
    const { details } = this;
    await Promise.all([...this.model.apps.keys()].map((app) => this.host.rpc('apps/detail', { id: app }).then((detail) => details.set(app, detail)).catch(() => details.delete(app))));
    if (this.selected === id) this.drawDetail();
  }
  private drawDetail() {
    const { detail, details, element, selected } = this, info = selected === null ? undefined : details.get(selected);
    detail.replaceChildren();
    if (!info) {
      detail.append(element('div', 'apps-summary', selected ? t('srf-viz.common.no_answer_disconnected') : t('srf-viz.apps.click_an_app_for_its')));
      return;
    }
    const others = [...details].filter(([id]) => id !== selected).map(([, other]) => other);
    const alsoIn = (kind: 'publishes' | 'services') => (name: string) => others.filter((other) => other[kind]?.includes(name)).map((other) => this.short(other));
    detail.append(element('div', 'apps-summary', t((tr) => [this.short(info), tr('srf-viz.apps.protocol', info.protocol), info.authenticated ? tr('srf-viz.apps.only_listed_apps') : tr('srf-viz.common.open_to_anyone'), ...(serversOf(info) ? [tr('srf-viz.common.connects_to', serversOf(info))] : [])].join(' · '))));
    detail.append(element('h3', '', t('srf-viz.apps.connections', (info.links || []).length)));
    for (const link of info.links || []) {
      detail.append(element('div', 'item', t((tr) => `${link.dir === 'out' ? '→' : '←'} ${this.short(link)}  ${link.endpoint}  ${ms(link.rtt_ms)}  ↑${human(link.tx_rate)}/s ↓${human(link.rx_rate)}/s  ${tr('srf-viz.apps.total', human(link.tx_bytes), human(link.rx_bytes))}  ${tr('srf-viz.apps.dropped_2', link.dropped)}`)));
    }
    this.section(t('srf-viz.common.publishes'), info.publishes, (name) => (SHARED.has(name) ? [] : alsoIn('publishes')(name)));
    this.section(t('srf-viz.common.subscribes'), info.subscribes, () => []);
    this.section(t('srf-viz.common.services'), info.services, alsoIn('services'));
  }
  private section(title: SrfViz.Said, items: string[] = [], alsoIn: (name: string) => string[]) {
    const { detail, element } = this;
    detail.append(element('h3', '', t((tr) => `${tr(title)} (${items.length})`)));
    for (const name of items) {
      const who = alsoIn(name);
      detail.append(element('div', who.length ? 'item warn' : 'item', who.length ? t('srf-viz.apps.also_2', name, who.join(', ')) : name));
    }
  }
}
