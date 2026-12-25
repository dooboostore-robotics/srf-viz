import { language, tr } from '../utils/i18n.ts';
import { element, button } from '../plugin-parts/util.ts';

// Apps 탭 (대시보드): srf/apps 를 낸 모든 App 마다 카드 하나 — "이름#id" · 포트 · 붙는 곳 · 마지막 수신 · 연결마다 왕복 지연 · 속도 · 큐 · 버림 · 1 분 추이.
//   srf 의 모든 것은 App 이다 — 구분 없이 카드마다 대상으로 · ★ 기준 · 2D / 3D 열기 · 그리기 켜고 끄기 (데이터가 없는 App 은 그냥 비어 있다).
//   다시 켠 App (같은 이름의 새 id) 의 옛 카드는 멈추는 즉시 새 것으로 합친다. 안 들리는 App 은 그 자리에 멈춘 채 흐려지다 사라진다.
//   App 찾기 = 같은 네트워크의 비콘 중 이 viz 에 안 붙은 App. 코어 2D · 3D 가 없는 ws (멀티 로봇) 는 여기서 "2D 맵" · "3D 맵" 을 등록한다.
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
  servers?: string[];
  authenticated?: boolean;
  relay?: boolean;
  relay_filter?: string[];
  links?: Link[];
  clocks?: { id: string; text: string; off?: boolean }[];
}
// srf/apps/<id> 의 답
interface AppDetail extends AppInfo { publishes?: string[]; subscribes?: string[]; services?: string[] }
interface Discovered { port?: number; self?: string; self_id?: string; apps?: { name: string; host: string; port: number; auth?: boolean }[] }

// 화면의 host 가운데 여기서 쓰는 것
interface AppsHost {
  addView(options: { id: string; title: string; robots: 'none' }): { panel: HTMLElement };
  addSceneView(options: { mode: SceneMode }): unknown;
  view(id: string): { open(): void } | null;
  onTopic(name: 'srf/apps', callback: (message: { data: string }) => void, options: { allOrigins: boolean }): unknown;
  rpc(method: 'apps/discover', params: { seconds: number }, timeoutMs?: number): Promise<Discovered | undefined>;
  rpc(method: 'apps/detail', params: { id: string }): Promise<AppDetail>;
  toast(text: string): void;
  reference(): string;
  setFocusRobot(origin: string): void;
  robots(): { origin: string; visible: boolean }[];
  robotLabel(origin: string): string;
  setRobotVisible(origin: string, on: boolean): void;
  setRobotLinks(links: Map<string, { rtt_ms: number | undefined }>): void;
  targetsText(): string;
  isTarget(origin: string): boolean;
  setTarget(origin: string, on: boolean): void;
}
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
function spark(values: number[], color: string) {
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
  const view = host.addView({ id: 'apps', title: tr('Apps'), robots: 'none' });  // 모든 App 을 함께 본다
  const style = document.createElement('style');
  style.textContent = STYLE;
  document.head.append(style);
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

  // ---- 뷰: 코어 2D · 3D 가 없으면 (멀티 로봇 ws) "2D 맵" · "3D 맵" 하나씩 — 헤더에서 고른 대상들을 그린다 (로봇마다 따로 여는 뷰는 없다) ----
  const builtin = !!host.view('map');
  if (!builtin) for (const mode of SCENES) host.addSceneView({ mode });
  // 카드의 2D / 3D: 그 로봇을 기준 ★ (대상에도) 으로 하고 맵 탭을 연다
  const openView = (origin: string, mode: SceneMode) => {
    host.setFocusRobot(origin);
    host.view(builtin ? mode : `${mode}@*`)?.open();
  };

  // ---- App 찾기 · 안내 (로봇이 붙어 올 이 viz 의 자리는 게이트웨이가 알려 준다) ----
  let peerPort = 0;
  let self = 'viz';
  let selfId = '';  // 이 viz App 의 id: 시계 차이는 이 App 이 잰 것을 쓴다
  const showHint = () => {
    hint.textContent = (peerPort
      ? tr('Robots connect to port %s of this PC (their SRF_VIZ_SERVER). If one is missing, check its engine, the Wi-Fi and the firewall of this PC.', peerPort)
      : tr('This viz connects to the port of the app (--server).')) + ' ' +
      tr('"Targets" in the header is the same choice as here and in the 2D/3D views. ☑ target: receives teleop, stop, SLAM and map load. ★ reference: the one robot for the view, goals and initialpose.');
  };
  host.rpc('apps/discover', { seconds: 0 }).then((reply) => { peerPort = reply?.port || 0; self = reply?.self || self; selfId = reply?.self_id || ''; showHint(); }).catch(() => showHint());
  showHint();
  const findButton = button(bar, tr('Find apps'), async () => {
    findButton.disabled = true;
    findButton.textContent = tr('Searching…');
    try {
      const reply = await host.rpc('apps/discover', { seconds: 1.5 }, 8000);  // 로봇 엔진은 1 초마다 알린다
      const now = Date.now();
      const others = (reply?.apps || []).filter((app) => app.name !== self);
      const missing = others.filter((app) => ![...apps.values()].some(({ info, at }) => info.app === app.name && now - at < STALE_MS));
      found.replaceChildren(...missing.map((app) => {
        const card = element('div', 'apps-card');
        const head = element('div', 'head');
        head.append(element('span', 'dot gone'), element('span', 'title', app.name));
        card.append(head, element('div', 'meta', `${tr('Found at %s, not connected to this viz. Check that its SRF_VIZ_SERVER is this PC.', `${app.host}:${app.port}`)}${app.auth ? ' ' + tr('It accepts only apps in its network.clients.') : ''}`));
        return card;
      }));
      host.toast(tr('Found on the network: %s · not connected: %s', others.length, missing.length));
    } catch (error) {
      host.toast(`${tr('Find apps')}: ${(error as Error).message}`);
    } finally {
      findButton.disabled = false;
      findButton.textContent = tr('Find apps');
    }
  });
  if (!builtin) for (const mode of SCENES) button(bar, mode === '3d' ? tr('Open the 3D map') : tr('Open the 2D map'), () => host.view(`${mode}@*`)?.open());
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
  }, { allOrigins: true });  // 앱마다 자기 것을 낸다 — 보는 로봇과 상관없이 다 받는다

  function linkStats(link: Link, key: string) {
    const stats = element('span', 'stats');
    const list = history.get(key) || [];
    const rtt = element('span', '', ms(link.rtt_ms));
    if (link.rtt_ms >= RTT_BAD_MS) rtt.classList.add('apps-bad');
    const dropping = list.length > 1 && list[list.length - 1].dropped > list[0].dropped;
    const dropped = element('span', dropping ? 'apps-bad' : '', tr('dropped %s', link.dropped));
    stats.append(rtt, spark(list.map((entry) => entry.rtt), 'var(--warn)'),
                 element('span', '', `↑${human(link.tx_rate)}/s ↓${human(link.rx_rate)}/s`),
                 spark(list.map((entry) => entry.rx + entry.tx), 'var(--blue)'),
                 element('span', '', tr('queue %s (%s)', link.queued, human(link.queued_bytes))), dropped);
    return stats;
  }

  // 카드 하나 = App 하나 (srf/apps 를 들은 것). 안 들리면 그 자리에 멈춘 채 점점 흐려지다 FORGET_MS 에 사라진다
  const cardEls = new Map<string, HTMLElement>();  // id → 카드 요소 (다시 그려도 자리 · 누른 상태가 그대로)
  let pressing = false;  // 누르는 동안 다시 그리지 않는다 (버튼이 바뀌어 누름이 사라지지 않게)
  grid.addEventListener('pointerdown', () => { pressing = true; });
  window.addEventListener('pointerup', () => { pressing = false; });
  const short = (info: AppId) => host.robotLabel(originOf(info));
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
    const known = new Set(host.robots().map((app) => app.origin));  // 이 viz 가 메시지를 받은 App (고를 수 있다)
    const isRobot = (info: AppId) => known.has(originOf(info));
    const robotEntries = [...apps.values()].filter(({ info }) => isRobot(info));
    const stale = [...apps.values()].filter((entry) => now - entry.at > STALE_MS).length;
    summary.textContent = apps.size
      ? `${tr('Apps: %s · targets: %s', apps.size, host.targetsText() || tr('all'))}${stale ? ' · ' + tr('silent: %s', stale) : ''} · ${tr('silent after %s s, gone after %s s', STALE_MS / 1000, FORGET_MS / 1000)}`
      : tr('Nothing on srf/apps yet (it comes every 2 s)');
    // 헤더 대상 고르기 층의 rtt: 그 App 의 연결 중 가장 짧은 왕복 (보통 이 viz 로의 연결 하나)
    host.setRobotLinks(new Map(robotEntries.map(({ info }) => {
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
      const robot = isRobot(info);
      const target = robot && host.isTarget(origin);
      const reference = robot && origin === focus;
      card.classList.toggle('target', target);
      const head = element('div', 'head');
      head.append(element('span', `dot ${live ? 'live' : 'gone'}`), element('span', 'title', short(info)));
      if (target) head.append(element('span', 'target', reference ? tr('★ reference · target') : tr('target')));
      const meta = element('div', 'meta', [
        info.listen ? tr('listens on :%s', info.listen) : tr('does not listen'),
        info.servers?.length ? tr('connects to %s', info.servers.join(', ')) : '',
        info.authenticated ? tr('checks keys') : tr('open to anyone'),
        `v${info.protocol}`,
        info.relay === false ? tr('no relay') : tr('relays %s', info.relay_filter?.length ? info.relay_filter.join(', ') : tr('all')),
      ].filter(Boolean).join(' · '));
      const heard = element('div', live ? 'heard' : 'heard apps-bad',
        tr('last heard %s', `${age < 1000 ? tr('just now') : tr('%s s ago', (age / 1000).toFixed(age < 10000 ? 1 : 0))} (${new Date(at).toLocaleTimeString(language)})`));
      // 그 App 의 시계 − 이 viz 의 시계 (이 viz 의 srf/apps 에 실려 온다, 문턱도 그쪽이 정한다)
      const clock = apps.get(selfId)?.info.clocks?.find((entry) => entry.id === id);
      const clockLine = element('div', clock?.off ? 'heard apps-bad' : 'heard',
        id === selfId ? tr('clock reference (this viz)') : clock ? tr('clock %s', clock.text) + (clock.off ? ' · ' + tr('The clock is off. Set it with chrony.') : '') : tr('clock unknown'));
      const links = element('div', 'links');
      for (const link of info.links || []) {
        const other = apps.get(link.id)?.info;
        const line = element('div', 'link');
        line.append(element('span', 'peer', `${link.dir === 'out' ? '→' : '←'} ${other ? short(other) : short({ app: link.app, id: link.id })}`));
        // 붙인 쪽 기록 (자식|부모) — 받은 쪽 카드도 같은 연결의 추이를 보여 준다
        line.append(linkStats(link, link.dir === 'out' ? `${id}|${link.id}` : `${link.id}|${id}`));
        links.append(line);
      }
      if (!(info.links || []).length) links.append(element('div', 'muted', tr('no connections')));
      card.replaceChildren(head, meta, heard, clockLine, links);
      if (robot) {  // 대상 · 2D / 3D · 그리기 (누르면 상세가 열리지 않게)
        const actions = element('div', 'actions');
        actions.addEventListener('click', (event) => event.stopPropagation());
        // 헤더의 대상 고르기와 같은 값: ☑ 대상 (명령을 같이 받음) · ★ 기준 (화면 · 목표 · initialpose)
        const targetLabel = element('label');
        const targetBox = document.createElement('input');
        targetBox.type = 'checkbox';
        targetBox.checked = target;
        targetBox.addEventListener('change', () => { host.setTarget(origin, targetBox.checked); renderCards(); });
        targetLabel.title = tr('Target: receives teleop, stop, SLAM and map load');
        targetLabel.append(targetBox, document.createTextNode(tr('Target')));
        actions.append(targetLabel);
        const star = button(actions, reference ? tr('★ Reference') : tr('☆ Make reference'), () => { host.setFocusRobot(origin); renderCards(); });
        star.title = tr('Reference ★: view, follow, goals and initialpose are those of this app (it also becomes a target)');
        button(actions, '2D', () => openView(origin, 'map')).title = tr('Make this app the reference ★ and open the 2D map');
        button(actions, '3D', () => openView(origin, '3d')).title = tr('Make this app the reference ★ and open the 3D map');
        const draw = element('label');
        const box = document.createElement('input');
        box.type = 'checkbox';
        box.checked = (host.robots().find((item) => item.origin === origin)?.visible) !== false;
        box.addEventListener('change', () => host.setRobotVisible(origin, box.checked));
        draw.title = tr('Draw this app in 2D and 3D (same as its check box on the left)');
        draw.append(box, document.createTextNode(tr('Draw')));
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
    detail.replaceChildren(element('div', 'apps-summary', tr('Loading…')));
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
      detail.append(element('div', 'apps-summary', selected ? tr('No answer (disconnected)') : tr('Click an app for its topics and services (click again to close)')));
      return;
    }
    const others = [...details.entries()].filter(([id]) => id !== selected).map(([, json]) => json);
    detail.append(element('div', 'apps-summary', [short(info), tr('protocol %s', info.protocol), info.authenticated ? tr('only listed apps') : tr('open to anyone'), ...(info.servers?.length ? [tr('connects to %s', info.servers.join(', '))] : [])].join(' · ')));
    const section = (title: string, items: string[], mark: (name: string) => string[]) => {
      detail.append(element('h3', '', `${title} (${items.length})`));
      for (const name of items) {
        const who = mark(name);
        detail.append(element('div', who.length ? 'item warn' : 'item', who.length ? tr('! %s (also %s)', name, who.join(', ')) : name));
      }
    };
    detail.append(element('h3', '', tr('Connections (%s)', (info.links || []).length)));
    for (const link of info.links || []) {
      detail.append(element('div', 'item', `${link.dir === 'out' ? '→' : '←'} ${short({ app: link.app, id: link.id })}  ${link.endpoint}  ${ms(link.rtt_ms)}  ↑${human(link.tx_rate)}/s ↓${human(link.rx_rate)}/s  ${tr('total ↑%s ↓%s', human(link.tx_bytes), human(link.rx_bytes))}  ${tr('dropped %s', link.dropped)}`));
    }
    section(tr('Publishes'), info.publishes || [], (name) => SHARED.has(name) ? [] : others.filter((json) => json.publishes?.includes(name)).map(short));
    section(tr('Subscribes'), info.subscribes || [], () => []);
    section(tr('Services'), info.services || [], (name) => others.filter((json) => json.services?.includes(name)).map(short));
  }

  // 펼친 상세도 5 초마다 다시 받는다 (열려 있는 동안만)
  setInterval(() => { if (selected !== null) refreshDetail(selected); }, 5000);
  setInterval(renderCards, 1000);  // 메시지마다 다시 그리면 누르기 어렵다 · "몇 초 전" 이 흐른다
  window.addEventListener('robot-focus', () => renderCards());
  window.addEventListener('robot-targets', () => renderCards());
  renderCards();
  renderDetail();
}
