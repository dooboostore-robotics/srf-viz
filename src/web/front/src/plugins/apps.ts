import { say, t } from '../utils/i18n.ts';
import { elementOf, button } from '../plugin-parts/util.ts';

// Apps 탭 (대시보드): srf/apps 를 낸 모든 App 마다 카드 하나 — "이름#id" · 포트 · 붙는 곳 · 마지막 수신 · 연결마다 왕복 지연 · 속도 · 큐 · 버림 · 1 분 추이.
//   srf 의 모든 것은 App 이다 — 구분 없이 카드마다 대상으로 · ★ 기준 · 2D / 3D 열기 · 그리기 켜고 끄기 (데이터가 없는 App 은 그냥 비어 있다).
//   다시 켠 App (같은 이름의 새 id) 의 옛 카드는 멈추는 즉시 새 것으로 합친다. 안 들리는 App 은 그 자리에 멈춘 채 흐려지다 사라진다.
//   App 찾기 = 같은 네트워크의 비콘 중 이 viz 에 안 붙은 App. 코어 2D · 3D 가 없는 ws (App 여럿) 는 여기서 "2D 맵" · "3D 맵" 을 등록한다.
// srf/apps 토픽 (App 마다 2 초마다 자기 소개) 로 갱신하고, App 을 누르면 apps/detail (= srf/apps/<id>) 로
// 내는 토픽 · 구독 · 서비스를 본다. 여러 App 이 같이 내는 토픽 · 주인이 둘 이상인 서비스는 ! (같은 App 을 두 번 띄운 실수).
const STALE_MS = 5000;    // 이만큼 안 들리면 끊김
const FORGET_MS = 60000;  // 이만큼 안 들리면 목록에서 뺀다
const HISTORY = 30;       // 연결마다 기록 (2 초 × 30 = 1 분)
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

// srf/apps 에 실려 오는 것 (srf-engine 의 net_peer.cpp)
interface Link { dir: 'in' | 'out'; id: string; app: string; endpoint: string; rtt_ms: number; tx_rate: number; rx_rate: number; tx_bytes: number; rx_bytes: number; dropped: number; queued: number; queued_bytes: number }
interface AppId { app: string; id: string }
interface AppInfo extends AppId {
  protocol: number;
  listen?: number;
  servers?: { name: string; address: string; connect: boolean; at?: string; fallback?: { servers: string[] } }[];
  authenticated?: boolean;
  relay?: { enabled: boolean; filter: { apps: string[]; servers: string[] | true } };
  links?: Link[];
  clocks?: { id: string; text: string; simulated?: boolean; off?: boolean }[];
}
// 붙어 가는 서버들 · 중계의 거르기를 글로 (srf-engine 의 net::server_text · relay_filter_text 와 같은 꼴)
const serversOf = (info: AppInfo) => (info.servers ?? []).filter((server) => server.connect).map((server) =>
  (server.name === server.address ? server.address : `${server.name} ${server.address}`) + (server.at && server.at !== server.address ? ` → ${server.at}` : '') +
  (server.fallback ? ` (${server.fallback.servers.join(', ')})` : '')).join(', ');
const filterOf = ({ filter }: NonNullable<AppInfo['relay']>) => [...filter.apps, ...(filter.servers === true ? ['servers'] : filter.servers.map((name) => `server ${name}`))].join(', ');
// srf/apps/<id> 의 답
interface AppDetail extends AppInfo { publishes?: string[]; subscribes?: string[]; services?: string[] }
interface Discovered { port?: number; self?: string; self_id?: string; apps?: { name: string; host: string; port: number; auth?: boolean }[] }

type AppsHost = {
  onTopic(name: 'srf/apps', callback: (message: { data: string }) => void, options: SrfViz.TopicOptions): () => void;
  rpc(method: 'apps/discover', params: { seconds: number }, timeoutMs?: number): Promise<Discovered | undefined>;
  rpc(method: 'apps/detail', params: { id: string }): Promise<AppDetail>;
  addSceneView(options: { mode: SceneMode }): SrfViz.View;
  setAppVisible(origin: string, on: boolean): void;
  setAppLinks(links: Map<string, { rtt_ms: number | undefined }>): void;
  targetsText(): string;
  isTarget(origin: string): boolean;
  setTarget(origin: string, on: boolean): void;
} & SrfViz.Host;
type SceneMode = 'map' | '3d';
const SCENES: SceneMode[] = ['map', '3d'];

const human = (bytes: number) => {
  const units = ['B', 'K', 'M', 'G'];
  let value = Number(bytes) || 0;
  let unit = 0;
  while (value >= 1024 && unit < units.length - 1) { value /= 1024; unit += 1; }
  return unit ? `${value.toFixed(1)}${units[unit]}` : `${Math.round(value)}${units[unit]}`;
};
const ms = (value?: number) => (value === undefined || value < 0 ? 'rtt -' : value < 10 ? `${value.toFixed(1)}ms` : `${Math.round(value)}ms`);
const originOf = (info: AppId) => `${info.app}#${info.id}`;  // 게이트웨이의 꼬리표 (이름#id 16 자리)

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

export function init(host: AppsHost) {
  const w = host.window, element = elementOf(w.document);
  const view = host.addView({ id: 'apps', title: t('srf-viz.common.apps'), apps: 'none' });  // 모든 App 을 함께 본다
  const style = element('style');
  style.textContent = STYLE;
  w.document.head.append(style);
  const root = element('div', 'apps-view');
  const left = element('div');
  const bar = element('div', 'apps-bar');
  const summary = element('div', 'apps-summary');
  const grid = element('div', 'apps-grid');
  const found = element('div', 'apps-grid apps-found');  // App 찾기: 네트워크에 있는데 이 viz 에 안 붙은 App
  const hint = element('div', 'apps-hint');
  left.append(bar, grid, found, hint);
  const detail = element('div', 'apps-detail');
  root.append(left, detail);
  view.panel.append(root);

  // ---- 뷰: 코어 2D · 3D 가 없으면 (App 이 여럿 붙는 ws) "2D 맵" · "3D 맵" 하나씩 — 헤더에서 고른 대상들을 그린다 (App 마다 따로 여는 뷰는 없다) ----
  const builtin = !!host.view('map');
  if (!builtin) for (const mode of SCENES) host.addSceneView({ mode });
  // 카드의 2D / 3D: 그 App 을 기준 ★ (대상에도) 으로 하고 맵 탭을 연다
  const openView = (origin: string, mode: SceneMode) => {
    host.setReference(origin);
    host.view(builtin ? mode : `${mode}@*`)?.open();
  };

  // ---- App 찾기 · 안내 (App 이 붙어 올 이 viz 의 자리는 게이트웨이가 알려 준다) ----
  let peerPort = 0;
  let self = 'viz';
  let selfId = '';  // 이 viz App 의 id: 시계 차이는 이 App 이 잰 것을 쓴다
  const showHint = () => {
    say(hint, t((tr) => (peerPort
      ? tr('srf-viz.apps.robots_connect_to_port_of', peerPort)
      : tr('srf-viz.apps.this_viz_connects_to_the')) + ' ' +
      tr('srf-viz.apps.targets_in_the_header_is')));
  };
  host.rpc('apps/discover', { seconds: 0 }).then((reply) => { peerPort = reply?.port || 0; self = reply?.self || self; selfId = reply?.self_id || ''; showHint(); }).catch(() => showHint());
  showHint();
  const findButton = button(bar, t('srf-viz.apps.find_apps'), async () => {
    findButton.disabled = true;
    say(findButton, t('srf-viz.apps.searching'));
    try {
      const reply = await host.rpc('apps/discover', { seconds: 1.5 }, 8000);  // 로봇 엔진은 1 초마다 알린다
      const now = Date.now();
      const others = (reply?.apps || []).filter((app) => app.name !== self);
      const missing = others.filter((app) => ![...apps.values()].some(({ info, at }) => info.app === app.name && now - at < STALE_MS));
      found.replaceChildren(...missing.map((app) => {
        const card = element('div', 'apps-card');
        const head = element('div', 'head');
        head.append(element('span', 'dot gone'), element('span', 'title', app.name));
        card.append(head, element('div', 'meta', t((tr) => `${tr('srf-viz.apps.found_at_not_connected_to_2', `${app.host}:${app.port}`)}${app.auth ? ' ' + tr('srf-viz.apps.it_accepts_only_apps_in') : ''}`)));
        return card;
      }));
      host.toast(t('srf-viz.apps.found_on_the_network_not', others.length, missing.length));
    } catch (error) {
      host.toast(t((tr) => `${tr('srf-viz.apps.find_apps')}: ${(error as Error).message}`));
    } finally {
      findButton.disabled = false;
      say(findButton, t('srf-viz.apps.find_apps'));
    }
  });
  if (!builtin) for (const mode of SCENES) button(bar, mode === '3d' ? t('srf-viz.apps.open_the_3d_map') : t('srf-viz.apps.open_the_2d_map'), () => host.view(`${mode}@*`)?.open());
  bar.append(summary);

  const apps = new Map<string, { info: AppInfo; at: number }>();     // id → { info, at }
  const history = new Map<string, { rtt: number; tx: number; rx: number; dropped: number }[]>();  // "자식|부모" (붙인 쪽 | 받은 쪽) → [{ rtt, tx, rx, dropped }]
  const details = new Map<string, AppDetail>();  // id → srf/apps/<id> 응답
  let selected: string | null = null;

  host.onTopic('srf/apps', (message) => {
    let info: AppInfo | undefined;
    try { info = JSON.parse(message.data); } catch { return; }
    if (!info?.id) return;
    apps.set(info.id, { info, at: Date.now() });
    for (const link of info.links || []) {
      if (link.dir !== 'out') continue;  // 연결마다 붙인 쪽 기록 하나만
      const key = `${info.id}|${link.id}`;
      const list = history.get(key) || [];
      list.push({ rtt: link.rtt_ms, tx: link.tx_rate, rx: link.rx_rate, dropped: link.dropped });
      if (list.length > HISTORY) list.shift();
      history.set(key, list);
    }
  }, { allOrigins: true });  // 앱마다 자기 것을 낸다 — 보는 App 과 상관없이 다 받는다

  function linkStats(link: Link, key: string) {
    const stats = element('span', 'stats');
    const list = history.get(key) || [];
    const rtt = element('span', '', ms(link.rtt_ms));
    if (link.rtt_ms >= RTT_BAD_MS) rtt.classList.add('apps-bad');
    const dropping = list.length > 1 && list[list.length - 1].dropped > list[0].dropped;
    const dropped = element('span', dropping ? 'apps-bad' : '', t('srf-viz.apps.dropped_2', link.dropped));
    stats.append(rtt, spark(w.document, list.map((entry) => entry.rtt), 'var(--warn)'),
                 element('span', '', `↑${human(link.tx_rate)}/s ↓${human(link.rx_rate)}/s`),
                 spark(w.document, list.map((entry) => entry.rx + entry.tx), 'var(--blue)'),
                 element('span', '', t('srf-viz.apps.queue_2', link.queued, human(link.queued_bytes))), dropped);
    return stats;
  }

  // 카드 하나 = App 하나 (srf/apps 를 들은 것). 안 들리면 그 자리에 멈춘 채 점점 흐려지다 FORGET_MS 에 사라진다
  const cardEls = new Map<string, HTMLElement>();  // id → 카드 요소 (다시 그려도 자리 · 누른 상태가 그대로)
  let pressing = false;  // 누르는 동안 다시 그리지 않는다 (버튼이 바뀌어 누름이 사라지지 않게)
  grid.addEventListener('pointerdown', () => { pressing = true; });
  w.addEventListener('pointerup', () => { pressing = false; });
  const short = (info: AppId) => host.appLabel(originOf(info));
  function renderCards() {
    if (pressing) return;
    const now = Date.now();
    const live = new Set([...apps.values()].filter((entry) => now - entry.at <= STALE_MS).map((entry) => entry.info.app));
    for (const [id, entry] of apps) {
      // 잊는다: 오래 안 들림 · 또는 다시 켠 App 의 옛 id (같은 이름이 새 id 로 들린다 — core::AppsModel 과 같은 규칙)
      if (now - entry.at > FORGET_MS || (now - entry.at > STALE_MS && live.has(entry.info.app))) {
        apps.delete(id);
        cardEls.get(id)?.remove();
        cardEls.delete(id);
      }
    }
    const focus = host.reference();
    const known = new Set(host.apps().map((app) => app.origin));  // 이 viz 가 메시지를 받은 App (고를 수 있다)
    const isKnown = (info: AppId) => known.has(originOf(info));
    const knownApps = [...apps.values()].filter(({ info }) => isKnown(info));
    const stale = [...apps.values()].filter((entry) => now - entry.at > STALE_MS).length;
    say(summary, apps.size
      ? t((tr) => `${tr('srf-viz.apps.apps_targets', apps.size, host.targetsText() || tr('srf-viz.common.all'))}${stale ? ' · ' + tr('srf-viz.apps.silent', stale) : ''} · ${tr('srf-viz.apps.silent_after_s_gone_after', STALE_MS / 1000, FORGET_MS / 1000)}`)
      : t('srf-viz.apps.nothing_on_srf_apps_yet'));
    // 헤더 대상 고르기 층의 rtt: 그 App 의 연결 중 가장 짧은 왕복 (보통 이 viz 로의 연결 하나)
    host.setAppLinks(new Map(knownApps.map(({ info }) => {
      const rtts = (info.links || []).map((link) => link.rtt_ms).filter((value) => value >= 0);
      return [originOf(info), { rtt_ms: rtts.length ? Math.min(...rtts) : undefined }];
    })));
    for (const [id, { info, at }] of [...apps].sort(([, a], [, b]) => short(a.info).localeCompare(short(b.info)))) {
      let card = cardEls.get(id);
      if (!card) {
        card = element('div', 'apps-card');
        card.addEventListener('click', () => select(id));
        cardEls.set(id, card);
      }
      grid.append(card);  // 정렬 순서대로 (이미 있으면 옮기기만)
      const age = now - at;
      const live = age <= STALE_MS;
      // 멈춘 뒤 흐려진다: 1 → 0.25 (FORGET_MS 에 사라진다)
      card.style.opacity = live ? '1' : String(Math.max(0.25, 1 - ((age - STALE_MS) / (FORGET_MS - STALE_MS)) * 0.75));
      card.classList.toggle('stale', !live);
      card.classList.toggle('selected', id === selected);
      const origin = originOf(info);
      const pickable = isKnown(info);
      const target = pickable && host.isTarget(origin);
      const reference = pickable && origin === focus;
      card.classList.toggle('target', target);
      const head = element('div', 'head');
      head.append(element('span', `dot ${live ? 'live' : 'gone'}`), element('span', 'title', short(info)));
      if (target) head.append(element('span', 'target', reference ? t('srf-viz.apps.reference_target') : t('srf-viz.common.target')));
      const meta = element('div', 'meta', t((tr) => [
        info.listen ? tr('srf-viz.apps.listens_on', info.listen) : tr('srf-viz.common.does_not_listen'),
        serversOf(info) ? tr('srf-viz.common.connects_to', serversOf(info)) : '',
        info.authenticated ? tr('srf-viz.common.checks_keys') : tr('srf-viz.common.open_to_anyone'),
        `v${info.protocol}`,
        info.relay?.enabled ? tr('srf-viz.common.relays', filterOf(info.relay) || tr('srf-viz.common.all')) : tr('srf-viz.common.no_relay'),
      ].filter(Boolean).join(' · ')));
      const heard = element('div', live ? 'heard' : 'heard apps-bad',
        t('srf-viz.common.last_heard', t((tr) => `${age < 1000 ? tr('srf-viz.common.just_now') : tr('srf-viz.common.s_ago_2', (age / 1000).toFixed(age < 10000 ? 1 : 0))} (${new Date(at).toLocaleTimeString(w.document.documentElement.lang)})`)));
      // 그 App 의 시계 − 이 viz 의 시계 (이 viz 의 srf/apps 에 실려 온다, 문턱도 그쪽이 정한다)
      const clock = apps.get(selfId)?.info.clocks?.find((entry) => entry.id === id);
      const clockLine = element('div', clock?.off ? 'heard apps-bad' : 'heard',
        id === selfId ? t('srf-viz.common.clock_reference_this_viz') : clock ? t((tr) => tr('srf-viz.common.clock', clock.simulated ? tr('srf-viz.common.simulated_time') : clock.text) + (clock.off ? ' · ' + tr('srf-viz.common.the_clock_is_off_set') : '')) : t('srf-viz.common.clock_unknown'));
      const links = element('div', 'links');
      for (const link of info.links || []) {
        const other = apps.get(link.id)?.info;
        const line = element('div', 'link');
        line.append(element('span', 'peer', `${link.dir === 'out' ? '→' : '←'} ${other ? short(other) : short({ app: link.app, id: link.id })}`));
        // 붙인 쪽 기록 (자식|부모) — 받은 쪽 카드도 같은 연결의 추이를 보여 준다
        line.append(linkStats(link, link.dir === 'out' ? `${id}|${link.id}` : `${link.id}|${id}`));
        links.append(line);
      }
      if (!(info.links || []).length) links.append(element('div', 'muted', t('srf-viz.common.no_connections')));
      card.replaceChildren(head, meta, heard, clockLine, links);
      if (pickable) {  // 대상 · 2D / 3D · 그리기 (누르면 상세가 열리지 않게)
        const actions = element('div', 'actions');
        actions.addEventListener('click', (event) => event.stopPropagation());
        // 헤더의 대상 고르기와 같은 값: ☑ 대상 (명령을 같이 받음) · ★ 기준 (화면 · 목표 · initialpose)
        const targetLabel = element('label');
        const targetBox = element('input');
        targetBox.type = 'checkbox';
        targetBox.checked = target;
        targetBox.addEventListener('change', () => { host.setTarget(origin, targetBox.checked); renderCards(); });
        say(targetLabel, t('srf-viz.apps.target_receives_teleop_stop_slam'), 'title');
        targetLabel.append(targetBox, say(element('span'), t('srf-viz.apps.target')));
        actions.append(targetLabel);
        const star = button(actions, reference ? t('srf-viz.apps.reference') : t('srf-viz.apps.make_reference_2'), () => { host.setReference(origin); renderCards(); });
        say(star, t('srf-viz.apps.reference_view_follow_goals_and'), 'title');
        say(button(actions, '2D', () => openView(origin, 'map')), t('srf-viz.apps.make_this_app_the_reference'), 'title');
        say(button(actions, '3D', () => openView(origin, '3d')), t('srf-viz.apps.make_this_app_the_reference_2'), 'title');
        const draw = element('label');
        const box = element('input');
        box.type = 'checkbox';
        box.checked = (host.apps().find((item) => item.origin === origin)?.visible) !== false;
        box.addEventListener('change', () => host.setAppVisible(origin, box.checked));
        say(draw, t('srf-viz.apps.draw_this_app_in_2d'), 'title');
        draw.append(box, say(element('span'), t('srf-viz.apps.draw')));
        actions.append(draw);
        card.append(actions);
      }
    }
  }

  // 누른 App 의 자세한 몫. ! 를 가리려면 다른 App 들 것도 필요하다 — 고를 때마다 모두 다시 받는다
  async function select(id: string) {
    selected = selected === id ? null : id;  // 같은 카드를 다시 누르면 닫는다 — 카드만 넓게 (대시보드)
    root.classList.toggle('with-detail', selected !== null);
    renderCards();
    if (selected === null) return;
    detail.replaceChildren(element('div', 'apps-summary', t('srf-viz.common.loading')));
    await refreshDetail(id);
  }

  async function refreshDetail(id: string) {
    await Promise.all([...apps.keys()].map((appId) => host.rpc('apps/detail', { id: appId })
      .then((json) => details.set(appId, json)).catch(() => details.delete(appId))));
    if (selected === id) renderDetail();
  }

  function renderDetail() {
    detail.replaceChildren();
    const info = selected === null ? undefined : details.get(selected);
    if (!info) {
      detail.append(element('div', 'apps-summary', selected ? t('srf-viz.common.no_answer_disconnected') : t('srf-viz.apps.click_an_app_for_its')));
      return;
    }
    const others = [...details.entries()].filter(([id]) => id !== selected).map(([, json]) => json);
    detail.append(element('div', 'apps-summary', t((tr) => [short(info), tr('srf-viz.apps.protocol', info.protocol), info.authenticated ? tr('srf-viz.apps.only_listed_apps') : tr('srf-viz.common.open_to_anyone'), ...(serversOf(info) ? [tr('srf-viz.common.connects_to', serversOf(info))] : [])].join(' · '))));
    const section = (title: SrfViz.Said, items: string[], mark: (name: string) => string[]) => {
      detail.append(element('h3', '', t((tr) => `${tr(title)} (${items.length})`)));
      for (const name of items) {
        const who = mark(name);
        detail.append(element('div', who.length ? 'item warn' : 'item', who.length ? t('srf-viz.apps.also_2', name, who.join(', ')) : name));
      }
    };
    detail.append(element('h3', '', t('srf-viz.apps.connections', (info.links || []).length)));
    for (const link of info.links || []) {
      detail.append(element('div', 'item', t((tr) => `${link.dir === 'out' ? '→' : '←'} ${short({ app: link.app, id: link.id })}  ${link.endpoint}  ${ms(link.rtt_ms)}  ↑${human(link.tx_rate)}/s ↓${human(link.rx_rate)}/s  ${tr('srf-viz.apps.total', human(link.tx_bytes), human(link.rx_bytes))}  ${tr('srf-viz.apps.dropped_2', link.dropped)}`)));
    }
    section(t('srf-viz.common.publishes'), info.publishes || [], (name) => SHARED.has(name) ? [] : others.filter((json) => json.publishes?.includes(name)).map(short));
    section(t('srf-viz.common.subscribes'), info.subscribes || [], () => []);
    section(t('srf-viz.common.services'), info.services || [], (name) => others.filter((json) => json.services?.includes(name)).map(short));
  }

  // 펼친 상세도 5 초마다 다시 받는다 (열려 있는 동안만)
  w.setInterval(() => { if (selected !== null) refreshDetail(selected); }, 5000);
  w.setInterval(renderCards, 1000);  // 메시지마다 다시 그리면 누르기 어렵다 · "몇 초 전" 이 흐른다
  host.references.subscribe(() => renderCards());
  host.targetChanges.subscribe(() => renderCards());
  renderCards();
  renderDetail();
}
