import { mat4Apply } from '../draw/mat4.ts';
import { drawParts } from '../draw/mesh3d.ts';
import { drawPoints } from '../draw/points3d.ts';
import { throttleTime } from '@dooboostore/core';
import * as gateway from './gateway.ts';
import { languageProblem, say, t, tr } from './i18n.ts';
import { KIND_NAMES, Writer, yawOf } from './messages.ts';
import { baseSettings, state } from './state.ts';
import { applyTransforms, frameTransform, frameTransform3d, lookup, robotHeight, robotPose, transformPoint } from './transforms.ts';
import { armPoints, isArmLink, urdfArmOrigin, urdfBoxes, urdfJointAxes, urdfLinkFrames, urdfMeshItems, urdfPosedLinks, urdfPrimitives, urdfTransforms, urdfVisuals, urdfWorkspace } from './urdf.ts';

const $ = (id) => document.getElementById(id);
const clamp = (value, min, max) => Math.max(min, Math.min(max, value));

// 서버가 아는 토픽 카탈로그와 현재 구독 상태. 플러그인이 추가한 토픽도 여기에 합친다.
const topicCatalog = new Map();
const taggedTopics = new Set();
const registeredTopics = new Map();  // 플러그인이 등록한 topic (재연결 때 게이트웨이가 비어 있어도 다시 등록한다)
let currentPluginEntry = null;

// ---- 화면 상태는 주소에 (SWC 의 라우터, 플러그인은 host.router): 기본과 다른 것만. 여럿이면 이름을 되풀이한다 (targets=pak&targets=pa23) ----
//   이름은 '무리.무엇' (off.로봇이름). 로봇은 이름으로 적는다 (#id 는 켤 때마다 바뀐다). 값은 남이 준 글이다: 아는 값인지 보고, HTML 로 넣지 않는다
const { router } = document.querySelector('#app');
const kept = (name) => router.getSearchParams().getAll(name).filter(Boolean);
const keep = (params) => {  // { 이름: 값들 }, [] = 기본값. 그대로면 쓰지 않는다 (브라우저는 주소를 너무 자주 바꾸는 것을 막는다)
  if (Object.entries(params).some(([name, values]) => values.join('\n') !== kept(name).join('\n'))) router.replaceUpsertSearchParam(params);
};
// 켬 · 끔 여럿: 기본과 다른 것만 'a' · '-b' (a 를 켰다, b 를 껐다)
const keptOn = (name, key, standard) => (kept(name).includes(key) ? true : kept(name).includes('-' + key) ? false : standard);
const withFlag = (list, key, on, standard) => [...list.filter((item) => item !== key && item !== '-' + key), ...(on === standard ? [] : [on ? key : '-' + key])];
const keptNumbers = (name) => { const all = kept(name)[0]?.split(',').map((item) => (item.trim() ? Number(item) : NaN)) ?? []; return all.every(Number.isFinite) ? all : []; };
const displayDefaults = new Map([['grid', true]]);  // 표시 → 처음 값 (기본과 다른 것만 주소에)
state.settings.grid = keptOn('displays', 'grid', true);
let activeControlTab = null, firstControlTab = null;
let urlStateReady = false;  // 플러그인을 다 부르고 주소가 말한 탭을 연 뒤
function scheduleUrlState() {
  if (!urlStateReady) return;
  keep({
    view: activeView ? [activeView] : [],
    tab: !activeControlTab || activeControlTab === firstControlTab ? [] : [activeControlTab],
    displays: [...displayDefaults].reduce((list, [key, standard]) => withFlag(list, key, state.settings[key], standard), kept('displays')),
  });
}

function topic(topicName) {
  return state.latest.get(topicName);
}

// 기준 ★ 이 있으면 그 App 에게만. 대상이 이미 붙은 것 (Teleop 탭) 은 그대로
function sendBinary(topicName, kind, payload) {
  if (state.focus && !topicName.includes('\0')) topicName = `${topicName}\0${state.focus}`;
  const sent = gateway.sendMessage(topicName, kind, payload);
  if (!sent) toast(t('srf-viz.viewer.not_connected_yet_try_again'));
  return sent;
}
// app 을 주면 그 App 에게 (예: 다른 App 의 저장된 지도 읽기), 아니면 기준 ★ 에게
const rpc = (method, params = {}, timeoutMs = 10000, app = undefined) => gateway.rpc(method, params, timeoutMs, app ?? state.focus);

function sendJointState(topicName, names, positions) {
  const writer = new Writer();
  writer.f64(Date.now() / 1000);
  writer.str('');
  writer.u32(names.length);
  for (const name of names) writer.str(name);
  writer.u32(positions.length);
  for (const position of positions) writer.f64(position);
  writer.u32(0);
  writer.u32(0);
  return sendBinary(topicName, 7, writer.result());
}
// lateral (linear.y) · vertical (linear.z) 은 드론 같은 로봇만 쓴다
// 주행 명령은 헤더에서 고른 대상 모두에게 (로봇이 없으면 — 로봇 한 대 직결 — 모두). to: 꼬리표 목록을 주면 그들에게 (전체 정지 · 빠진 대상 세우기)
function sendTwist(topicName, linear, angular, lateral = 0, vertical = 0, to = null) {
  const list = to || targetOrigins();
  if (!list.length && allApps().length) return false;  // App 이 붙었는데 대상이 아직 없다 (0.5 초 안): 모두에게 몰지 않는다
  const writer = new Writer();
  writer.f64(linear); writer.f64(lateral); writer.f64(vertical);
  writer.f64(0); writer.f64(0); writer.f64(angular);
  return sendBinary(list.length ? [topicName, ...list].join('\0') : topicName, 1, writer.result());
}
function sendString(topicName, text) {
  const writer = new Writer();
  writer.str(text);  // u16 길이: 65535 바이트까지 — 긴 것은 부르는 쪽이 나눠 보낸다
  return sendBinary(topicName, 2, writer.result());
}
// 그 토픽의 큰 메시지가 얼마나 왔나: '로봇에서 40 %' · '화면으로 40 %' ('' = 오는 중이 아니다)
function receivingText(topicName, origin = '') {
  const now = gateway.receiving(topicName, origin);
  if (!now) return '';
  return now.from === 'robot' ? t('srf-viz.viewer.from_the_robot', `${now.percent} %`) : t('srf-viz.viewer.to_the_screen', `${now.percent} %`);
}
function forgetLatest(topicName, origin) {
  state.latestByOrigin.get(topicName)?.delete(origin);
  if (sharedLatest.get(topicName)) sharedLatest.delete(topicName);
  if (origin) apps.get(origin)?.latest.delete(topicName);
}

function onTopic(topicName, callback, options = {}) {
  if (currentPluginEntry) {
    const source = currentPluginEntry.title || currentPluginEntry.name || 'plugin';
    const key = `${source}:${topicName}`;
    if (!taggedTopics.has(key)) {
      const known = topicCatalog.get(topicName);
      if (known) {
        taggedTopics.add(key);
        const params = { name: topicName, kind: known.kind, source, subscribe: false };
        registeredTopics.set(key, params);
        rpc('topic/register', params).then(() => refreshTopics()).catch(() => {});
      } else if (Number.isInteger(options.kind)) {
        taggedTopics.add(key);
        const params = { name: topicName, kind: options.kind, qos: options.qos || 'sensor', source, subscribe: true };
        registeredTopics.set(key, params);
        rpc('topic/register', params).then(() => refreshTopics()).catch((error) => {
          toast(`topic ${topicName}: ${error.message}`);
        });
      }
    }
  }
  if (!state.subscribers.has(topicName)) state.subscribers.set(topicName, new Set());
  state.subscribers.get(topicName).add(callback);
  if (options.allOrigins) allOriginCallbacks.add(callback);  // 보는 로봇과 상관없이 모든 로봇 것을 받는다 (Teleop · Diagnostics · Apps)
  // 늦게 구독해도 낸 App 마다 마지막 값을 하나씩 받는다 (callback(값, 낸 App))
  const byOrigin = state.latestByOrigin.get(topicName);
  if (byOrigin) {
    for (const [origin, latest] of byOrigin) {
      if (!latest || !(options.allOrigins || isFocused(origin))) continue;
      try { callback(latest, origin); } catch (error) { console.error(error); }
    }
  }
  if (options.onDemand) gateway.listenOnDemand(topicName, 1);
  return () => { if (state.subscribers.get(topicName)?.delete(callback) && options.onDemand) gateway.listenOnDemand(topicName, -1); };
}

function emit(topicName, value, origin = '', focused = true, onlyFocusedSubscribers = false) {
  const subscribers = state.subscribers.get(topicName);
  if (!subscribers) return;
  for (const callback of subscribers) {
    const all = allOriginCallbacks.has(callback);
    if ((!focused && !all) || (onlyFocusedSubscribers && all)) continue;
    try { callback(value, origin); } catch (error) { console.error(error); }
  }
}

// ---- 보는 로봇 (멀티 로봇): 코어 상태 (latest · tf) 와 기본 구독은 그 로봇 것만 ----
const allOriginCallbacks = new WeakSet();
const sharedTf = state.tf;          // 로봇 구분 없이 모든 tf (로봇 한 대 · 꼬리표 없는 것)
const sharedLatest = state.latest;  // 로봇 구분 없이 토픽마다 마지막 값
const originName = (origin) => origin.replace(/#[0-9a-f]+$/, '');  // "pak#00f7d6c3…" → "pak"
const originId = (origin) => (origin.match(/#([0-9a-f]+)$/) || [])[1] || '';
const isFocused = (origin) => !state.focus || !origin || origin === state.focus;
// 로봇 (= 낸 App, 꼬리표 "이름#id"): 이름이 같아도 id 가 다르면 다른 로봇이다. 마지막 값 · tf · 표시 켜고 끄기 · 토픽 통계를 따로 든다
const apps = new Map();
// 로봇마다 끈 표시 (off.<이름>, '*' = 그 로봇을 안 그린다)
function saveAppDisplays(app) {
  keep({ ['off.' + app.name]: [...(app.visible ? [] : ['*']), ...Object.keys(app.settings).filter((key) => app.settings[key] === false)] });
}
function appOf(origin) {
  let app = apps.get(origin);
  if (!app) {
    const off = kept('off.' + originName(origin));
    app = { origin, name: originName(origin), id: originId(origin), latest: new Map(), tf: new Map(), stats: new Map(),
      settings: Object.fromEntries(off.map((key) => [key, false])), visible: !off.includes('*'), at: 0 };
    apps.set(origin, app);
    renderAppPanels();
  }
  return app;
}
// 이름만 받았으면 (예전 저장 · Qt 와 같은 이름 지정) 그 이름의 첫 로봇
function resolveApp(key) {
  if (!key || apps.has(key)) return key;
  return [...apps.keys()].find((origin) => originName(origin) === key) || key;
}
// App 을 보이는 꼴 하나 (모든 목록 · 이름표 · 고르기): "이름#id" (id 앞 6 자리, 아는 App 과 겹치면 더 길게) — 이름은 App 의 네트워크 이름 (= 호스트 이름 = artifacts/<이름>), 바꾸지 않는다
function appLabel(origin) {
  if (!origin) return '';
  const id = originId(origin);
  if (!id) return origin;
  let digits = 6;
  for (const other of apps.values()) while (other.id !== id && digits < 16 && other.id.startsWith(id.slice(0, digits))) digits += 1;
  return `${originName(origin)}#${id.slice(0, digits)}`;
}
// 그 로봇의 값 · tf 로 fn 을 부른다 (플러그인 표시는 host.latest · lookup 으로 읽으므로 그대로 그 로봇 것을 그린다)
function withApp(app, fn) {
  if (!app) return fn();
  const saved = [state.latest, state.tf, state.drawing];
  state.latest = app.latest;
  state.tf = app.tf;
  state.drawing = app;
  try { return fn(); } finally { [state.latest, state.tf, state.drawing] = saved; }
}
// 2D · 3D 뷰마다 그릴 로봇 (화면 안 체크박스): 뷰 id → 꼬리표 Set. 없으면 (null) 모두. 로봇 뷰는 처음에 그 로봇만
const viewAppSelection = new Map();
// 로봇 = odom 을 냈거나 로봇 몸 프레임 (…base_link · base_footprint) TF 를 낸 App (Qt · TUI 의 core::Robots 와 같은 규칙).
//   App 사이에 구분이 없다 (로봇 · viz · probe · tui 모두 같다): 대상 고르기 · App 표 · host.apps() 는 붙은 App 모두 (이름순)
function allApps() { return [...apps.values()].sort((a, b) => a.origin.localeCompare(b.origin)); }
// 여러 로봇 뷰에서 끈 로봇 (hide.<뷰 id> = 이름들) 은 새로고침 · 다시 연결 뒤에도 꺼 둔다. 새로 붙은 로봇은 켜진 채
const viewAppsOff = (id) => new Set(kept('hide.' + id));
const saveViewAppsOff = (id, names) => keep({ ['hide.' + id]: [...names] });
function viewSelection(id = activeView) {
  if (!viewAppSelection.has(id)) {
    const stored = viewAppsOff(id);  // 없음 = 모두 그린다 (무엇을 그릴지는 헤더의 대상이 정한다)
    viewAppSelection.set(id, stored.size ? { has: (origin) => !stored.has(originName(origin)) } : null);
  }
  return viewAppSelection.get(id);
}
// 그릴 App: 헤더에서 고른 대상 중 이 뷰에서 끄지 않은 것 (기준 ★ 은 늘 — 따라가기 · 정보 줄이 그 App). 데이터가 없는 App 은 그냥 비어 있다.
//   꼬리표 없는 데이터 (로봇 한 대 직결) 면 [null]
function drawnApps() {
  if (!apps.size) return [null];
  const selection = viewSelection();
  const targets = new Set(targetOrigins());
  return [...apps.values()].filter((app) => app.visible && (!targets.size || targets.has(app.origin)) &&
    (!selection || selection.has(app.origin) || app.origin === state.focus));
}
// 지도 출처 (2D · 3D 오른쪽 아래 지도 고르기 — host.setMapSource): undefined = 로봇마다 자기 지도 (겹쳐),
//   '로봇 꼬리표' = 그 로봇의 지도만 바닥에 (그 로봇을 체크 안 했어도), 'static' = 로봇 지도는 안 그린다 (플러그인이 받아 온 저장 지도를 once 표시로)
let mapSource;
// 이 표시를 그릴 로봇들: 지도 표시 (mapLayer) 는 지도 출처만, 나머지 (TF · 모델 · scan …) 는 체크한 로봇들
function overlayApps(overlay, drawn) {
  if (!overlay.mapLayer || mapSource === undefined || !apps.size) return drawn;
  return mapSource !== 'static' && apps.has(mapSource) ? [apps.get(mapSource)] : [];
}
// 화면 안 (2D · 3D 왼쪽 아래) 로봇 체크박스: 체크 = 이 뷰에 그린다 (여럿이면 겹쳐), 이름 누르기 = 명령 대상 (보는 로봇)
let viewAppsSignature = '';
let viewAppExtra = null;  // host.setViewAppExtra: 로봇 줄에 덧붙일 것 (origin) → { note, tone }
function renderViewApps() {
  const box = document.getElementById('view-apps');
  if (!box) return;
  const mode = viewMode();
  const kind = viewRegistry.get(activeView)?.apps ?? (mode === 'map' || mode === '3d' ? 'scene' : 'target');
  box.hidden = targetOrigins().length < 1 || apps.size < 2 || kind !== 'scene';  // 2D · 3D 만 — 대상 · 기준은 헤더가 고른다
  const mapBox = document.getElementById('view-map');
  // 두 상자는 3D 에서 아래 줄 (controls3d) 위로: 줄이 길어지거나 좁은 화면에서 접혀도 가리지 않는다
  const above = mode === '3d' ? `${controls3d.offsetHeight + 16}px` : '';
  box.style.bottom = above;
  if (mapBox) {  // 오른쪽 아래 지도 고르기 (host.addSceneControl): 2D · 3D 에서만
    mapBox.hidden = kind !== 'scene' || !apps.size || !mapBox.childElementCount;
    mapBox.style.bottom = above;
  }
  if (box.hidden) return;
  const scene = kind === 'scene';
  const selection = viewSelection();
  const targets = new Set(targetOrigins());
  const list = allApps().filter((app) => targets.has(app.origin)).sort((a, b) => a.origin.localeCompare(b.origin));  // 대상만
  const extras = new Map(scene && viewAppExtra ? list.map((app) => [app.origin, viewAppExtra(app.origin) || null]) : []);
  const signature = activeView + '#' + kind + '#' + state.focus + '#' + targetOrigins().join(',') + '#' + list.map((app) => `${app.origin}:${appLabel(app.origin)}:${!selection || selection.has(app.origin)}:${performance.now() - app.at < 5000}:${extras.get(app.origin)?.note}:${extras.get(app.origin)?.tone}:${displayList.map((item) => `${app.settings[item.key] !== false}${baseSettings[item.key] ? 1 : 0}`).join('')}`).join('|');
  if (signature === viewAppsSignature) return;
  viewAppsSignature = signature;
  box.replaceChildren();
  const title = document.createElement('div');
  title.className = 'view-apps-title';
  say(title, t('srf-viz.viewer.apps_what_to_draw_reference'));
  box.append(title);
  const nameButton = (app) => {
    const name = document.createElement('span');
    name.className = 'view-app-name';
    name.textContent = (app.origin === state.focus ? '★ ' : '') + appLabel(app.origin);
    say(name, app.origin === state.focus ? t('srf-viz.viewer.reference_follow_info_line_goals') : app.origin, 'title');
    return name;
  };
  const dotOf = (app) => {
    const dot = document.createElement('span');
    dot.className = `dot ${performance.now() - app.at < 5000 ? 'on' : 'off'}`;
    return dot;
  };
  // 2D · 3D: 표 — 행 = 로봇, 열 = 그리기 · 표시 (TF · Scan · Points · 모델 · 경로). 칸은 그 로봇만 (왼쪽 Robots 의 로봇별 토글과 같은 값)
  const columns = viewAppColumns();
  const table = document.createElement('table');
  table.className = 'view-app-table';
  const head = table.createTHead().insertRow();
  for (const text of [t('srf-viz.viewer.all'), t('srf-viz.common.robot'), ...columns.map((column) => column.label)]) {
    const th = document.createElement('th');
    say(th, text);
    head.append(th);
  }
  // 둘째 머리줄: 세로 전체 토글 — 그 열을 모든 App 에서 한 번에 (전체 열 = 모든 App 켜기 · 끄기)
  const allRow = table.tHead.insertRow();
  allRow.className = 'view-app-all';
  const allCheck = (checked, title, onChange, disabled = false) => {
    const th = document.createElement('th');
    const box = document.createElement('input');
    box.type = 'checkbox';
    box.checked = checked;
    box.disabled = disabled;
    say(box, title, 'title');
    box.addEventListener('change', () => onChange(box.checked));
    th.append(box);
    allRow.append(th);
  };
  allCheck(list.every((app) => !selection || selection.has(app.origin)), t('srf-viz.viewer.show_or_hide_all_apps'), (on) => {
    saveViewAppsOff(activeView, on ? new Set() : new Set(list.map((app) => app.name)));
    viewAppSelection.delete(activeView);
    renderViewApps();
  });
  { const th = document.createElement('th'); say(th, t('srf-viz.viewer.all')); th.className = 'view-app-all-label'; allRow.append(th); }
  for (const column of columns) {
    const globallyOff = column.keys.every((key) => !baseSettings[key]);
    allCheck(!globallyOff && list.every((app) => column.keys.some((key) => app.settings[key] !== false)), t('srf-viz.viewer.show_or_hide_for_all', column.label), (on) => {
      if (on && globallyOff) for (const key of column.keys) applyViewSetting(key, true);
      for (const app of list) {
        for (const key of column.keys) app.settings[key] = on;
        saveAppDisplays(app);
      }
      appPanelsBuilt = '';
      renderAppPanels();
      renderViewApps();
    });
  }
  const body = table.createTBody();
  for (const app of list) {
    const row = body.insertRow();
    row.className = `view-app${app.origin === state.focus ? ' focus' : ''}`;
    const drawCell = row.insertCell();
    const check = document.createElement('input');
    check.type = 'checkbox';
    check.checked = !selection || selection.has(app.origin);
    say(check, t('srf-viz.viewer.show_or_hide_this_robot'), 'title');
    check.addEventListener('change', () => {
        const off = viewAppsOff(activeView);
      if (check.checked) off.delete(app.name); else off.add(app.name);
      saveViewAppsOff(activeView, off);
      viewAppSelection.delete(activeView);
      renderViewApps();
    });
    drawCell.append(check);
    const nameCell = row.insertCell();
    nameCell.className = 'view-app-who';
    nameCell.append(dotOf(app), nameButton(app));
    const extra = extras.get(app.origin);
    if (extra?.note) {  // 이 로봇이 지금 보는 지도 (srf-map)
      const note = document.createElement('div');
      note.className = `view-app-note ${extra.tone || ''}`;
      say(note, extra.note);
      nameCell.append(note);
    }
    for (const column of columns) {
      const cell = row.insertCell();
      const box = document.createElement('input');
      box.type = 'checkbox';
      const globallyOff = column.keys.every((key) => !baseSettings[key]);
      box.checked = column.keys.some((key) => app.settings[key] !== false) && !globallyOff;
      box.classList.toggle('globally-off', globallyOff);  // 위 도구 줄에서 꺼져 있다 — 체크하면 그것도 켠다
      say(box, globallyOff ? t('srf-viz.viewer.off_in_the_tool_bar', column.keys.join(', ')) : t((tr) => `${appLabel(app.origin)}: ${tr(column.label)} (${column.keys.join(', ')})`), 'title');
      box.addEventListener('change', () => {
        if (box.checked && globallyOff) for (const key of column.keys) applyViewSetting(key, true);
        for (const key of column.keys) app.settings[key] = box.checked;
        saveAppDisplays(app);
        appPanelsBuilt = '';  // 왼쪽 Robots 의 같은 토글도 다시
        renderAppPanels();
        renderViewApps();
      });
      cell.append(box);
    }
  }
  box.append(table);
}
// 로봇 표의 열: 있는 표시만 (플러그인이 더한 것). 한 칸이 여러 표시를 같이 켜고 끈다
function viewAppColumns() {
  const have = new Set(displayList.map((item) => item.key));
  const columns = [
    { label: 'TF', keys: ['tf', 'axes'] },
    { label: t('srf-viz.common.scan'), keys: ['scan'] },
    { label: t('srf-viz.viewer.points'), keys: [...have].filter((key) => /points/.test(key) && !key.startsWith('map')) },
    { label: t('srf-viz.viewer.model'), keys: ['robot', 'urdf_visual'] },
    { label: t('srf-viz.common.plan'), keys: ['path'] },
    { label: t('srf-viz.common.local_plan'), keys: ['local_plan'] },
    { label: t('srf-viz.common.trail'), keys: ['trail'] },
    { label: t('srf-viz.viewer.markers'), keys: ['map_markers', 'map_zones'] },  // srf-map markers 플러그인이 있을 때만
  ];
  return columns.map((column) => ({ ...column, keys: column.keys.filter((key) => have.has(key)) })).filter((column) => column.keys.length);
}
setInterval(renderViewApps, 500);
function setFocusApp(key = '') {
  if (!choosingTargets) savedReference = '';  // 이제 고른 것이 ★: 저장해 둔 로봇이 나중에 붙어도 바꾸지 않는다
  const origin = resolveApp(key);
  if (origin === state.focus) return;
  state.focus = origin;
  const app = origin ? appOf(origin) : null;
  if (app) targetNames.add(app.name);  // ★ 은 늘 대상 안
  state.latest = app ? app.latest : sharedLatest;
  state.tf = app ? app.tf : sharedTf;
  state.appConnected = !app || app.latest.size > 0;
  renderAppPanels();
  renderViewApps();
  updateAppStatus();
  window.dispatchEvent(new CustomEvent('app-reference', { detail: origin }));
  targetsChanged();
  // 지도 · 경로처럼 마지막 값을 들고 그리는 플러그인이 새 로봇 것을 받게 다시 준다
  for (const [topicName, byOrigin] of state.latestByOrigin) {
    for (const [origin, value] of byOrigin) {
      if (origin && value && isFocused(origin)) emit(topicName, value, origin, true, true);
    }
  }
}

// 다시 켠 로봇: 같은 이름의 새 App (id 다름) 이 살아 있으면 끊긴 옛 App 은 잊는다 — 표 · 이름 꼬리 (· id) · 보는 로봇이 새 것으로
//   (안 그러면 보는 로봇이 죽은 옛 id 에 남아 명령 · 패널이 아무 데도 안 갔다)
function forgetRestartedApps() {
  const now = performance.now();
  for (const [origin, app] of apps) {
    if (now - app.at < 5000) continue;
    const fresh = [...apps.values()].find((other) => other !== app && other.name === app.name && now - other.at < 5000);
    if (!fresh) continue;
    apps.delete(origin);
    for (const byOrigin of state.latestByOrigin.values()) byOrigin.delete(origin);
    if (state.focus === origin) {
      choosingTargets = true;  // 사람이 고른 것이 아니다
      try { setFocusApp(fresh.origin); } finally { choosingTargets = false; }
    }
    appPanelsBuilt = '';
  }
}
setInterval(forgetRestartedApps, 1000);

// ---- 대상 (명령을 같이 받는 로봇들) · 기준 ★ (= state.focus: 화면 · 따라가기 · 한 로봇에게만 가는 명령) — core::Robots 와 같은 규칙 ----
//   로봇이 있으면 대상은 1 대 이상, 기준은 대상 안. 대상 모두에게: 텔레옵 · 정지 · 내비 취소 · SLAM 시작/정지 · 지도 load/unload · 충돌 토글
//   (host.sendTwist · host.rpcTargets). 기준에게만: 목표 · initialpose · 경유점 · 경로 미리보기 · 지도 저장/복사 · 장치 패널 (host.rpc · sendBinary).
//   사람이 고른 것만 이름으로 주소에 적는다 (targets=기준&targets=나머지…). 저절로 고른 것은 적지 않는다
const targetNames = new Set();
const savedTargets = kept('targets');
let savedReference = savedTargets[0];
let choosingTargets = false;  // 저절로 고르는 중 (ensureTargets)
const savedApplied = new Set();  // 저장한 고름을 이미 적용한 이름 (붙을 때 한 번)
const liveApp = (app) => performance.now() - app.at < 5000;
// 이름의 지금 꼬리표 (다시 켠 로봇은 살아 있는 새 것)
function originOfName(name) { const list = allApps().filter((app) => app.name === name); return (list.find(liveApp) || list[0])?.origin || ''; }
function targetOrigins() { return [...new Set([...targetNames].map(originOfName).filter(Boolean))].sort(); }
function targetsText() {
  const count = targetOrigins().length;
  return state.focus ? `★ ${appLabel(state.focus)}${count > 1 ? ` +${count - 1}` : ''}` : '';
}
let targetsSignature = '';
function targetsChanged() {
  if (!allApps().length) return;
  const signature = targetOrigins().join(',') + '#' + state.focus;
  if (signature === targetsSignature) return;
  targetsSignature = signature;
  const reference = originName(state.focus);
  gateway.pickApps([...new Set(targetOrigins().map(originName))]);
  if (!choosingTargets) keep({ targets: [reference, ...[...targetNames].filter((name) => name !== reference)].filter(Boolean) });
  renderTargetButton();
  renderTargetMenu();
  viewAppsSignature = '';
  renderViewApps();
  renderAppPanels();
  window.dispatchEvent(new CustomEvent('app-targets'));
}
// 로봇이 붙고 떨어질 때 (0.5 초마다): 저장한 고름 적용 · 대상 1 대 이상 · 기준은 대상 안 · 다시 켠 로봇은 새 꼬리표로
function ensureTargets() {
  choosingTargets = true;
  try { chooseTargets(); } finally { choosingTargets = false; }
}
function chooseTargets() {
  const list = allApps();
  if (!list.length) { renderTargetButton(); return; }
  let reference = '';
  for (const app of list) {
    if (savedApplied.has(app.name)) continue;
    savedApplied.add(app.name);
    if (savedTargets.includes(app.name)) targetNames.add(app.name);
    if (savedReference === app.name) reference = app.origin;
  }
  // 대상이 없거나 저절로 고를 것이 아닌 App 뿐이면: 고를 만한 App 중 첫째 (없으면 아무 App — core::Robots 와 같다).
  //   고를 것이 아닌 것 = 받는 것 (구독 · 서비스) 이 없는 App (중계만 하는 router), 이 viz 자신 (사람이 골라 주소에 적힌 것이면 둔다):
  //   viz 의 소식이 로봇보다 먼저 온 날은 viz 가 ★ 로 남아 화면이 비었다
  const picked = kept('targets');
  const passOver = (app) => !app || app.silent || (app.origin === gateway.selfOrigin() && !picked.includes(app.name));
  if (targetOrigins().every((origin) => passOver(apps.get(origin)))) {
    const next = list.find((app) => !passOver(app));
    if (next) targetNames.clear();
    if (next || !targetOrigins().length) targetNames.add((next || apps.get(state.focus) || list[0]).name);
  }
  const current = apps.get(state.focus);
  if (reference) setFocusApp(reference);
  else if (!current || !targetNames.has(current.name)) setFocusApp(targetOrigins()[0]);
  else if (originOfName(current.name) !== state.focus) setFocusApp(originOfName(current.name));
  targetsChanged();
  renderTargetButton();
  renderTargetMenu();
}
setInterval(ensureTargets, 500);
function setTargeted(origin, on) {
  const name = originName(origin);
  if (on) targetNames.add(name);
  else {
    if (!targetNames.has(name)) return;
    if (targetOrigins().length <= 1) { toast(t('srf-viz.viewer.at_least_one_target_is')); return; }
    targetNames.delete(name);
    sendTwist('cmd_vel_teleop', 0, 0, 0, 0, [origin]);  // 빠지는 로봇은 세운다
    if (originName(state.focus) === name) setFocusApp(targetOrigins()[0]);
  }
  targetsChanged();
}
// 그 로봇만 대상 + 기준 ★ (층에서 줄 몸체를 누를 때)
function selectOnlyTarget(origin) {
  setFocusApp(origin);
  const dropped = targetOrigins().filter((other) => other !== origin);
  targetNames.clear();
  targetNames.add(originName(origin));
  if (dropped.length) sendTwist('cmd_vel_teleop', 0, 0, 0, 0, dropped);  // 빠지는 로봇은 세운다
  targetsChanged();
}
function selectAllTargets() { for (const app of allApps()) if (!app.silent) targetNames.add(app.name); targetsChanged(); }
function selectNoTargets() {
  const dropped = targetOrigins().filter((origin) => origin !== state.focus);
  targetNames.clear();
  if (state.focus) targetNames.add(originName(state.focus));
  if (dropped.length) sendTwist('cmd_vel_teleop', 0, 0, 0, 0, dropped);
  targetsChanged();
}
// 대상 모두에게 같은 rpc (차례 없이 동시에). [{ origin, value } | { origin, error }] — 로봇이 없으면 꼬리표 '' 하나 (모두)
function rpcTargets(method, params = {}, timeoutMs = 10000) {
  const list = targetOrigins();
  if (!list.length && allApps().length) return Promise.resolve([{ origin: '', error: new Error(tr('srf-viz.viewer.no_target_yet_try_again')) }]);
  const one = (origin) => rpc(method, params, timeoutMs, origin || undefined).then((value) => ({ origin, value }), (error) => ({ origin, error }));
  return Promise.all(list.length ? list.map(one) : [one('')]);
}
// 기준에게만 가는 명령을 보낼 때: 대상이 여럿이면 알린다
function noteReferenceOnly(what) {
  if (targetOrigins().length > 1) toast(t('srf-viz.viewer.only_reference', what, appLabel(state.focus)), 4000, true);
}

// 헤더 오른쪽 대상 고르기: 단추 "대상 ★ robot1#9b9993 +1 ▾" → 떠 있는 층 (붙은 App 모두 — 구분 없이 이름순: ☑ 대상 · ★ 기준 · ● 연결 · 이름#id · rtt · 마지막 수신)
let appLinks = new Map();  // host.setAppLinks (Apps 플러그인): 꼬리표 → { rtt_ms }
function renderTargetButton() {
  const picker = $('target-picker');
  if (!picker) return;
  const has = allApps().length > 0;
  picker.hidden = false;  // 붙은 App 이 없어도: 여기서 첫 App 을 더한다
  $('app-status').hidden = has;  // App 이 붙어 있으면 연결 상태는 층의 점이 보인다
  $('target-text').textContent = has ? targetsText() : '';
}
let targetMenu = null;
function closeTargetMenu() {
  if (!targetMenu) return;
  targetMenu.done();
}
function openTargetMenu() {
  if (targetMenu) { closeTargetMenu(); return; }
  const button = $('target-button');
  const menu = document.createElement('div');
  menu.className = 'target-menu';
  menu.setAttribute('role', 'listbox');
  menu.setAttribute('aria-multiselectable', 'true');
  say(menu, t('srf-viz.viewer.target_robots'), 'ariaLabel');
  menu.tabIndex = -1;
  const head = document.createElement('div');
  head.className = 'target-menu-head';
  say(head, t('srf-viz.viewer.target_receives_the_commands_reference'));
  const list = document.createElement('div');
  list.className = 'target-menu-list';
  const foot = document.createElement('div');
  foot.className = 'target-menu-foot';
  const all = document.createElement('button');
  all.type = 'button';
  say(all, t('srf-viz.common.select_all'));
  all.addEventListener('click', selectAllTargets);
  const none = document.createElement('button');
  none.type = 'button';
  say(none, t('srf-viz.common.select_none'));
  say(none, t('srf-viz.viewer.keeps_only_the_reference'), 'title');
  none.addEventListener('click', selectNoTargets);
  const keys = document.createElement('span');
  keys.className = 'muted';
  say(keys, t('srf-viz.common.space_target_enter_reference_esc'));
  foot.append(all, none, ...$('e-stop').all(), keys);  // 줄의 오른쪽 끝: 골랐는지와 상관없이 붙어 있는 로봇 모두. 글쇠 설명은 그 아래 줄
  const servers = document.createElement('srf-app-servers');
  menu.append(head, list, foot, servers);
  const rect = button.getBoundingClientRect();
  menu.style.right = `${Math.max(4, window.innerWidth - rect.right)}px`;  // 헤더 오른쪽 끝: 단추 오른쪽에 맞춰 아래로 (화면 밖으로 안 나가게)
  menu.style.top = `${rect.bottom + 4}px`;
  document.body.append(menu);
  button.setAttribute('aria-expanded', 'true');
  let active = Math.max(0, allApps().findIndex((app) => app.origin === state.focus));
  const rows = () => [...list.querySelectorAll('.target-row')];
  const focusRow = (index) => {
    const all = rows();
    if (!all.length) return;
    active = (index + all.length) % all.length;
    all[active].focus();
  };
  menu.addEventListener('keydown', (event) => {
    event.stopPropagation();  // 층이 열린 동안 WASD · F 같은 지도 키가 먹지 않게
    if (event.key !== 'Escape' && !list.contains(event.target) && event.target !== menu) return;  // 서버를 적는 칸 · 단추의 글쇠다
    const row = rows()[active];
    const origin = row?.dataset.origin;
    if (event.key === 'Escape') { event.preventDefault(); closeTargetMenu(); button.focus(); }
    else if (event.key === 'ArrowDown') { event.preventDefault(); focusRow(active + 1); }
    else if (event.key === 'ArrowUp') { event.preventDefault(); focusRow(active - 1); }
    // e · p · ! · P 는 단추를 누른 것과 같다. r 은 풀기 (Qt · 터미널과 같은 글쇠)
    else if (['e', 'p', 'r', '!', 'P'].includes(event.key)) { event.preventDefault(); if (event.key === 'r') $('e-stop').reset(apps.get(origin)?.id); else (['!', 'P'].includes(event.key) ? menu.querySelector('.target-menu-foot') : event.target.closest('.target-row'))?.querySelector(`.stop-toggle.${['e', '!'].includes(event.key) ? 'e_stop' : 'e_pause'}`)?.click(); }
    else if (event.key === ' ' && origin) { event.preventDefault(); setTargeted(origin, !targetNames.has(originName(origin))); }
    else if ((event.key === '*' || event.key === 'Enter') && origin) { event.preventDefault(); setFocusApp(origin); }
  });
  list.addEventListener('focusin', (event) => {
    const index = rows().indexOf(event.target.closest('.target-row'));
    if (index >= 0) active = index;
  });
  const outside = (event) => { if (!menu.contains(event.target) && !button.contains(event.target)) closeTargetMenu(); };
  const escape = (event) => { if (event.key === 'Escape') { event.stopPropagation(); closeTargetMenu(); button.focus(); } };  // 층 밖에 포커스가 있어도
  document.addEventListener('pointerdown', outside, true);
  document.addEventListener('keydown', escape, true);
  targetMenu = {
    list,
    done() {
      menu.remove();
      button.setAttribute('aria-expanded', 'false');
      document.removeEventListener('pointerdown', outside, true);
      document.removeEventListener('keydown', escape, true);
      targetMenu = null;
    },
  };
  renderTargetMenu();
  focusRow(active);
}
// 열려 있는 동안 0.5 초마다 · 바뀔 때 그 자리에서 고친다 (줄을 새로 만들지 않아 키보드 자리가 남는다)
function renderTargetMenu() {
  if (!targetMenu) return;
  const { list } = targetMenu;
  if (list.querySelector('button:active')) return;  // 손가락이 눌린 동안은 그대로: 단추를 새로 만들면 그 누름 (E-STOP) 이 사라진다
  const appsNow = allApps();
  const signature = appsNow.map((app) => app.origin).join('|');
  if (list.dataset.signature !== signature) {
    list.dataset.signature = signature;
    list.replaceChildren(...appsNow.map((app) => {
      const row = document.createElement('div');
      row.className = 'target-row';
      row.dataset.origin = app.origin;
      row.tabIndex = 0;
      row.setAttribute('role', 'option');
      const check = document.createElement('input');
      check.type = 'checkbox';
      check.tabIndex = -1;
      say(check, t('srf-viz.viewer.target_receives_the_commands_space'), 'title');
      check.addEventListener('change', () => setTargeted(app.origin, check.checked));
      const star = document.createElement('button');
      star.type = 'button';
      star.className = 'target-star';
      star.tabIndex = -1;
      say(star, t('srf-viz.viewer.reference_view_follow_goals_initialpose'), 'title');
      star.addEventListener('click', () => setFocusApp(app.origin));
      const dot = document.createElement('span');
      const name = document.createElement('span');
      name.className = 'target-name';
      const rtt = document.createElement('span');
      rtt.className = 'target-rtt muted';
      const age = document.createElement('span');
      age.className = 'target-age muted';
      const stop = document.createElement('span');  // 맨 끝: 이 App 만의 E-STOP (components/EStop.ts)
      stop.className = 'e-stop';
      stop.addEventListener('click', (event) => event.stopPropagation());  // 이 칸은 줄을 고르지 않는다. 비켜 눌러도
      stop.addEventListener('keydown', (event) => { if (event.key === ' ' || event.key === 'Enter') event.stopPropagation(); });  // 단추의 글쇠다: 대상 · 기준을 바꾸지 않는다
      row.append(check, star, dot, name, rtt, age, stop);
      row.addEventListener('click', (event) => { if (event.target !== check && event.target !== star) selectOnlyTarget(app.origin); });  // 몸체 = 그놈만 대상 + ★
      return row;
    }));
  }
  const now = performance.now();
  for (const row of list.querySelectorAll('.target-row')) {
    const app = apps.get(row.dataset.origin);
    if (!app) continue;
    $('e-stop').fill(row.lastElementChild, app.id);
    const [check, star, dot, name, rtt, age] = row.children;
    const targeted = targetNames.has(app.name) && originOfName(app.name) === app.origin;
    const reference = app.origin === state.focus;
    check.checked = targeted;
    row.setAttribute('aria-selected', String(targeted));
    row.classList.toggle('reference', reference);
    star.textContent = reference ? '★' : '☆';
    star.setAttribute('aria-pressed', String(reference));
    const live = liveApp(app);
    dot.className = `target-dot ${live ? 'on' : 'off'}`;
    say(dot, live ? t('srf-viz.viewer.connected') : t('srf-viz.viewer.lost_nothing_heard_for_over'), 'title');
    dot.textContent = live ? '●' : '○';
    name.textContent = appLabel(app.origin);
    const link = appLinks.get(app.origin);
    rtt.textContent = live && Number.isFinite(link?.rtt_ms) ? `${link.rtt_ms.toFixed(0)} ms` : '';
    const seconds = app.at ? (now - app.at) / 1000 : Infinity;
    say(age, !Number.isFinite(seconds) ? t('srf-viz.common.not_heard') : seconds < 1 ? t('srf-viz.common.just_now') : t('srf-viz.common.s_ago_2', seconds.toFixed(seconds < 10 ? 1 : 0)));
  }
}
$('target-button')?.addEventListener('click', openTargetMenu);
// 패널 맨 위 한 줄: 이 패널의 명령이 갈 곳. all = 대상 모두 ("→ ★ robot1(…) +1"), 아니면 기준 ★ 에게만
function addRouteLine(parent, all, note = '') {
  const line = document.createElement('div');
  line.className = 'panel-route';
  parent.prepend(line);
  const refresh = () => {
    const count = targetOrigins().length;
    line.hidden = !state.focus;
    if (line.hidden) return;
    say(line, all
      ? t((tr) => `→ ${targetsText()}${count > 1 ? ' ' + tr('srf-viz.common.all_targets') : ''}${note ? ` · ${tr(note)}` : ''}`)
      : t((tr) => `→ ★ ${appLabel(state.focus)}${count > 1 ? ' ' + tr('srf-viz.viewer.reference_only') : ''}`));
    line.title = targetOrigins().map(appLabel).join(', ');
  };
  window.addEventListener('app-targets', refresh);
  window.addEventListener('app-reference', refresh);
  setInterval(refresh, 1000);
  refresh();
}

// ---- 왼쪽 App 토픽: 헤더에서 고른 App (대상) 마다 보이기 · 표시 켜고 끄기 · 그 App 이 내는 토픽 (Hz) ----
const displayList = [];  // addDisplay 가 모은다: { key, label, color, topics }
let appPanelsBuilt = '';
function renderAppPanels() {
  const holder = document.getElementById('app-panels');
  if (!holder) return;
  const shown = targetOrigins().map((origin) => apps.get(origin));
  holder.closest('section').hidden = !shown.length;
  const signature = shown.map((app) => app.origin).join('|') + '#' + displayList.length + '#' + state.focus;
  if (signature !== appPanelsBuilt) {
    appPanelsBuilt = signature;
    const folded = new Set([...holder.querySelectorAll('details:not([open])')].map((item) => item.dataset.app));
    holder.replaceChildren();
    for (const app of shown) {
      const details = document.createElement('details');
      details.className = 'app-panel';
      details.dataset.app = app.origin;
      details.open = !folded.has(app.origin);  // 새로 고른 App 은 펼쳐서
      const summary = document.createElement('summary');
      const visible = document.createElement('input');
      visible.type = 'checkbox';
      visible.checked = app.visible;
      say(visible, t('srf-viz.viewer.draw_this_robot_in_2d'), 'title');
      visible.addEventListener('click', (event) => event.stopPropagation());
      visible.addEventListener('change', () => { app.visible = visible.checked; saveAppDisplays(app); });
      const dot = document.createElement('span');
      dot.className = 'dot';
      const name = document.createElement('span');
      name.className = 'app-name';
      name.title = app.origin;
      summary.append(visible, dot, name);
      const displaysBox = document.createElement('div');
      displaysBox.className = 'displays app-displays';
      for (const { key, label, topics } of displayList) {
        if (topics?.length) continue;  // 토픽이 있는 표시는 창의 도구 줄 · App 표에서
        const row = document.createElement('label');
        const box = document.createElement('input');
        box.type = 'checkbox';
        box.checked = app.settings[key] !== false;
        box.addEventListener('change', () => { app.settings[key] = box.checked; saveAppDisplays(app); });
        row.append(box, say(document.createElement('span'), label));
        displaysBox.append(row);
      }
      const topicsBox = document.createElement('div');
      topicsBox.className = 'app-topics';
      details.append(summary, displaysBox, topicsBox);
      holder.append(details);
    }
  }
  const now = performance.now();
  // 내는 App 이 없는 토픽 (viz 플러그인이 받으려고 걸어 둔 것): 주인은 그것을 구독한 viz 자신 — viz App 아래에 "받기만" 으로 둔다
  const published = new Set();
  for (const app of apps.values()) {
    for (const name of app.stats.keys()) published.add(name);
    for (const name of app.publishes || []) published.add(name);
  }
  const waiting = [...topicCatalog.keys()].filter((name) => !published.has(name));
  for (const details of holder.children) {
    const app = apps.get(details.dataset.app);
    if (!app) continue;
    details.querySelector('.dot').className = `dot ${now - app.at < 5000 ? 'on' : 'off'}`;
    details.querySelector('.app-name').textContent = appLabel(app.origin);
    if (!details.open) continue;
    // 이 App 에서 받은 토픽: 구독 체크 (게이트웨이가 토픽 이름 단위로 켜고 끈다 — 모든 App 의 같은 이름이 같이) · 이 App 에서의 Hz · 종류. 누르면 자세히
    // 이 App 이 내는 토픽 (srf/apps 의 publishes — 아직 메시지가 안 온 것도) + 실제로 받은 토픽. viz 가 받을 줄 모르는 (등록 안 된) 토픽은 흐리게 · 토글 없이
    const mine = app.origin === gateway.selfOrigin() ? waiting : [];  // viz 자신: 구독만 하고 아무도 안 내는 토픽도 그 주인으로
    const names = [...new Set([...(app.publishes || []), ...app.stats.keys(), ...mine])].sort((a, b) => a.localeCompare(b));
    const rows = names.map((topicName) => {
      const onlySubscribed = mine.includes(topicName) && !app.stats.has(topicName) && !(app.publishes || new Set()).has(topicName);
      const stats = app.stats.get(topicName) || {};
      const known = topicCatalog.has(topicName);
      const info = topicCatalog.get(topicName) || { name: topicName, subscribed: false };
      const subscribed = known && info.subscribed !== false && !(info.muted || []).includes(app.name);  // App 단위 구독
      const row = document.createElement('div');
      row.className = `topic app-topic${subscribed ? '' : ' off'}`;
      if (!known) say(row, t('srf-viz.viewer.not_registered_in_viz_so', topicName), 'title');
      if (onlySubscribed) say(row, t('srf-viz.viewer.subscribed_to_by_but_no', topicName, appLabel(app.origin)), 'title');
      const main = document.createElement('div');
      main.className = 'topic-main';
      const checkbox = document.createElement('input');
      checkbox.type = 'checkbox';
      checkbox.checked = subscribed;
      checkbox.disabled = !known;
      say(checkbox, t('srf-viz.viewer.subscribe_receive_this_topic_from', appLabel(app.origin)), 'title');
      checkbox.addEventListener('click', (event) => event.stopPropagation());
      checkbox.addEventListener('change', () => {
        const on = checkbox.checked;
        rpc(on ? 'topic/subscribe' : 'topic/unsubscribe', onlySubscribed ? { name: topicName } : { name: topicName, app: app.name }).then((reply) => {
          if (!reply?.ok) throw new Error(tr(reply?.error || 'Subscribing failed'));
          refreshTopics();
        }).catch((error) => {
          checkbox.checked = !on;
          toast(`topic ${topicName}: ${error.message}`);
        });
      });
      const nameNode = document.createElement('span');
      nameNode.className = 'name';
      nameNode.textContent = topicName;
      const hz = document.createElement('span');
      hz.className = 'hz';
      hz.textContent = stats.hz ? stats.hz.toFixed(1) : '-';
      const meta = document.createElement('span');
      meta.className = 'meta';
      meta.classList.toggle('attention', Boolean(info.attention));
      meta.title = info.stats || '';  // 이 viz 가 받은 수 · 버린 수 · 나이 · deadline (모든 App 의 같은 이름을 더한 것)
      say(meta, t((tr) => (info.kind !== undefined ? topicMetaText(info) : '') + (onlySubscribed ? ' · ' + tr('srf-viz.viewer.nobody_publishes_it') : '')));
      main.append(checkbox, nameNode, hz, meta);
      main.addEventListener('click', () => topicWindow.open(topicName));
      row.append(main);
      return row;
    });
    const legend = document.createElement('div');  // 머리줄: 토픽 줄과 같은 칸
    legend.className = 'app-topic-legend';
    for (const [text, title] of [[t('srf-viz.viewer.sub'), t('srf-viz.viewer.receive_this_topic_from_this')], [t('srf-viz.common.topic'), t('srf-viz.viewer.topics_this_app_publishes')], ['Hz', t('srf-viz.viewer.rate_received_from_this_app')]]) {
      const cell = document.createElement('span');
      say(cell, text);
      say(cell, title, 'title');
      legend.append(cell);
    }
    details.querySelector('.app-topics').replaceChildren(legend, ...rows);
  }
  // 공용 Topics: viz 플러그인이 받으려고 걸어 둔 토픽 중 어느 App 도 내지 않는 것만 (내는 App 이 있으면 — 아직 한 번도 안 왔어도 — 그 App 아래에 있다).
  //   예: DepthProcessorNode 가 없는 로봇의 camera/depth/image_rect_raw/process, 2D 라이다 로봇의 costmap_voxels. 없으면 섹션을 숨긴다
  const seen = new Set();
  for (const app of apps.values()) {
    for (const name of app.stats.keys()) seen.add(name);
    for (const name of app.publishes || []) seen.add(name);  // App 정보 (srf/apps/<id>) 가 알려 준 내는 토픽
  }
  if (gateway.selfOrigin() && apps.has(gateway.selfOrigin())) for (const name of waiting) seen.add(name);  // 내는 App 없는 토픽은 viz App 아래 (받기만)
  const left = topicList.hide(seen);
  const topicsSection = document.getElementById('topics-section');
  if (topicsSection) {
    topicsSection.style.display = apps.size > 0 && left === 0 ? 'none' : '';  // (섹션 CSS 가 display 를 정해 hidden 속성이 안 먹는다)
    say(topicsSection.querySelector('h2'), apps.size > 0 ? t('srf-viz.viewer.topics_nobody_publishes_them') : t('srf-viz.common.topics'));
    say(topicsSection, apps.size > 0 ? t('srf-viz.viewer.topics_the_viz_plugins_wait') : '', 'title');
  }
}
setInterval(renderAppPanels, 1000);
// App 마다 내는 토픽 (전체 소개 — app/info → 그 App 의 srf/apps/<id>): 처음 보이면 바로, 그 뒤로 5 초마다. App 아래 토픽 목록이 이것으로 (아직 메시지가 안 온 토픽도)
setInterval(() => {
  const now = performance.now();
  for (const app of apps.values()) {
    if (now - app.at > 5000 || now - app.asked < 5000) continue;  // 끊긴 App 은 건너뛴다
    app.asked = now;
    rpc('app/info', { app: app.origin }, 3000).then((info) => {
      if (Array.isArray(info?.publishes)) {
        const first = !app.publishes;
        app.publishes = new Set(info.publishes);
        if (first) renderAppPanels();
      }
      if (typeof info?.receives === 'number') app.silent = info.receives === 0;
    }).catch(() => {});
  }
}, 500);

function toast(message, ms = 4000, ok = false) {  // ok: 됐다는 말 · 알림 (초록), 아니면 안 됐다는 말 (빨강)
  $('toast').show(message, ms, ok);  // components/Toast.ts
}

$('e-stop').page = { toast, changed: renderTargetMenu };  // components/EStop.ts

let currentPluginView = null;
const viewRegistry = new Map();
let activeView = null;
// 가운데 탭 줄과 끝의 "+ ▾" (닫힌 뷰를 골라 다시 연다 — components/ViewTabs.ts)
const viewTabs = $('view-tabs');
viewTabs.page = { activate: activateView, open: (id) => viewRegistry.get(id).open(), close: (id) => viewRegistry.get(id).close() };
const showViewTabs = () => viewTabs.show(viewRegistry.values(), activeView);
showViewTabs();
// 지금 뷰가 닫히거나 지워졌다: 열린 첫 뷰로 (없으면 빈 가운데)
function activateNextView() {
  activeView = null;
  const next = [...viewRegistry.values()].find((view) => !view.closed);
  if (next) activateView(next.id);
  else viewTools.show(null);
}
function setViewClosed(view, closed) {
  if (view.closed === closed) return;
  view.closed = closed;
  showViewTabs();
  keep({ views: withFlag(kept('views'), view.key, !closed, view.standardOpen) });
  if (closed) {
    view.panel.classList.remove('active');
    const sceneMode = sceneViews.get(view.id);
    if (sceneMode && sceneHolders[sceneMode] === view.panel) moveScene(sceneMode, sceneHomes[sceneMode]);  // 화면을 원래 자리로
    if (activeView === view.id) activateNextView();
  }
  scheduleUrlState();
}
const sceneViews = new Map();  // 장면 뷰 id → 'map' | '3d' (host.addSceneView — 코어 2D/3D 화면을 그 탭에서 그린다)
const viewMode = (id = activeView) => sceneViews.get(id) ?? id;  // 'map' · '3d' · 그 밖의 뷰 id

const pluginHints = [];  // host.addHint — 2D · 3D 화면의 안내 줄 끝에 플러그인이 붙인 글
function renderHint() {
  const mode = viewMode();
  say($('hint'), mode === '3d'
    ? t((tr) => [tr('srf-viz.viewer.left_drag_orbit_right_shift'), ...pluginHints.map((hint) => tr(hint))].join(' · '))
    : mode === 'map'
      ? t((tr) => [tr('srf-viz.common.drag_pan_wheel_zoom_click'), ...pluginHints.map((hint) => tr(hint))].join(' · '))
      : '');  // 플러그인의 탭은 자기 자리에 설명을 둔다 (화면 위에 떠서 겹치지 않게)
}

function activateView(id) {
  const selected = viewRegistry.get(id);
  if (!selected || selected.closed) {
    return;
  }
  activeView = id;
  for (const item of viewRegistry.values()) {
    item.panel.classList.toggle('active', item.id === id);
  }
  showViewTabs();
  const sceneMode = sceneViews.get(id);
  if (sceneMode) moveScene(sceneMode, selected.panel);  // 코어 2D/3D 화면 (canvas · 위에 얹힌 것들) 을 이 탭으로 옮긴다
  renderHint();
  viewTools.show(selected.tools === true ? 'scene' : Array.isArray(selected.tools) ? id : null);
  viewTools.sync();
  renderViewApps();
  scheduleUrlState();
  if (typeof resizeCanvas === 'function') {
    resizeCanvas();
  }
}

// 도구 줄 (탭 줄 바로 아래, components/ViewTools.ts) 은 지금 뷰의 버튼 묶음만 보인다: 'scene' = 코어 2D · 3D 화면 토글 (Grid + addOverlay 의 tool) —
//   addView({ tools: true }) 인 뷰 (2D · 3D · 로봇 뷰 · MoveIt), addView({ tools: [{ label, key }] }) 는 그 뷰만의 묶음 (열쇠 = 뷰 id)
const viewTools = $('view-tools');
viewTools.page = { isOn: (key) => Boolean(state.settings[key]), toggle: (key) => applyViewSetting(key, !state.settings[key]) };
viewTools.add('scene', 'grid', t('srf-viz.common.grid'));  // 나머지 (Visual · Collision · Axes · Scan …) 는 플러그인이 addOverlay 의 tool 로 더한다

function applyViewSetting(key, value) {
  state.settings[key] = value;
  scheduleUrlState();
  viewTools.sync();
  if (!value) return;
  // 켰는데 그 토픽의 구독이 꺼져 있으면 아무것도 안 보인다: 구독도 켠다
  for (const name of displayList.find((item) => item.key === key)?.topics ?? []) {
    const info = topicCatalog.get(name);
    if (info?.subscribed === false) setTopicSubscribed(name, true).catch(() => {});
    for (const app of info?.muted ?? []) rpc('topic/subscribe', { name, app }).then(refreshTopics).catch(() => {});
  }
}

function topicMetaText(info) {
  return `${info.stats_short ? `${info.stats_short} · ` : ''}${KIND_NAMES[info.kind] ?? info.kind} · ${info.source || 'core'}`;
}

// 토픽 창 (components/TopicWindow.ts)
const topicWindow = $('topic-window');
topicWindow.page = {
  topic: (name) => topicCatalog.get(name),
  kindName: (kind) => KIND_NAMES[kind] ?? kind,
  stats: (name) => state.stats.get(name),
  message: (name) => state.latest.get(name),
  detail: (name) => rpc('topic/detail', { name }, 30000),  // 답하지 않는 App 이 있으면 그 시간 제한만큼 걸린다
  subscribe: setTopicSubscribed,
  toast: (text, ok) => toast(text, 4000, ok),
};

// 왼쪽 토픽 목록 (components/TopicList.ts)
const topicList = $('topics');
topicList.page = {
  meta: topicMetaText,
  rate(name) { const hz = state.stats.get(name)?.hz; return receivingText(name) || (hz ? hz.toFixed(1) : '-'); },
  open: (name) => topicWindow.open(name),
  subscribe: setTopicSubscribed,
  toast,
};

// 사용자가 끈 topic 은 새로고침 · 재연결 뒤에도 꺼 둔다 (플러그인이 다시 구독해도 끈다)
const topicsOff = () => new Set(kept('topicsoff'));
function rememberTopicOff(name, off) {
  const set = topicsOff();
  if (off) set.add(name); else set.delete(name);
  keep({ topicsoff: [...set] });
}

function renderTopics(topics) {
  const off = topicsOff();
  for (const info of topics) {
    if (!info.subscribed || !off.has(info.name)) continue;
    info.subscribed = false;  // 화면은 바로 꺼진 것으로, 게이트웨이에도 끈다
    rpc('topic/unsubscribe', { name: info.name }).catch(() => {});
  }
  topicCatalog.clear();
  for (const info of topics) topicCatalog.set(info.name, info);
  topicList.show(topics);
  topicWindow.refresh();
}

async function refreshTopics() {
  try {
    const response = await rpc('topic/list');
    renderTopics(Array.isArray(response.topics) ? response.topics : []);
  } catch (error) {
    // websocket 연결 전/게이트웨이 재시작 중에는 조용히 넘어간다.
  }
}

async function registerTopic({ name, kind, qos = 'default', source, subscribe = true, onDemand: demand = false }) {
  if (!name) throw new Error('a topic name is needed');
  if (!Number.isInteger(kind)) throw new Error('a topic kind is needed');
  const owner = source || currentPluginEntry?.title || currentPluginEntry?.name || 'plugin';
  const params = { name, kind, qos, source: owner, subscribe, on_demand: demand };
  registeredTopics.set(`${owner}:${name}`, params);  // 재연결 때 다시 등록
  const response = await rpc('topic/register', params);
  if (!response.ok) throw new Error(response.error || 'topic register failed');
  await refreshTopics();
  return response;
}

async function setTopicSubscribed(name, subscribed) {
  rememberTopicOff(name, !subscribed);  // 일부러 켠 · 끈 것이다: 켰는데 "꺼 둔 topic" 기억이 5 초 뒤 다시 끄지 않게
  const response = await rpc(subscribed ? 'topic/subscribe' : 'topic/unsubscribe', { name });
  if (!response.ok) throw new Error(response.error || 'topic subscription failed');
  await refreshTopics();
  return response;
}

function enhancePanel(section) {
  if (!section || section.dataset.collapsible === '1') return;
  const heading = section.querySelector(':scope > h2');
  if (!heading) return;
  section.dataset.collapsible = '1';
  heading.setAttribute('role', 'button');
  heading.setAttribute('tabindex', '0');
  heading.setAttribute('aria-expanded', String(!section.classList.contains('collapsed')));

  const toggle = () => {
    const collapsed = !section.classList.contains('collapsed');
    section.classList.toggle('collapsed', collapsed);
    heading.setAttribute('aria-expanded', String(!collapsed));
  };
  heading.addEventListener('click', toggle);
  heading.addEventListener('keydown', (event) => {
    if (event.key === 'Enter' || event.key === ' ' || event.key === 'Spacebar') {
      event.preventDefault();
      toggle();
    }
  });
}

const host = {
  // 화면에서 고른 것은 주소에: SWC 의 라우터. router.getSearchParams().getAll(이름) · router.replaceUpsertSearchParam({ 이름: 값들 }), [] = 기본값
  router,
  app: document.querySelector('#app'),  // SwcAppInterface: 언어가 바뀌면 app.observeMessage('viz:lang-changed') 로 안다 (t() · say() 로 적은 글은 저절로 바뀐다)
  onTopic,
  // 지도 위에 덧그린다: { key, label, visible, draw2d(ctx, { worldToScreen, screenToWorld, scale }), draw3d(ctx, { project3d }) }
  //   key·label: 켜고 끌 수 있는 표시 (visible: 처음 켜짐 여부, 기본 true). tool = 2D·3D 창 위쪽 도구 줄의 켜고 끄는 단추 이름. visible: false 면 tool 을 꼭 준다 (안 그러면 켤 곳이 없다)
  //   order (2D 그리는 순서, 작을수록 먼저 · 기본 60) · order3d (3D, 기본 order) · bounds() → {minX, minY, maxX, maxY} (Fit 이 맞춘다)
  //   draw 없이 key·label·tool 만 주면 다른 표시가 읽는 켜고 끄기 칸만 생긴다 (예: URDF visual · collision)
  // 지도 출처: undefined (로봇마다 자기 지도) · 로봇 꼬리표 (그 로봇 지도만) · 'static' (로봇 지도는 안 그린다 — once 표시가 그린다)
  //   overlay.mapLayer: 지도 표시 (지도 출처만 그린다) · overlay.once: 로봇마다가 아니라 한 번만 그린다
  setMapSource(source) { mapSource = source || source === 'static' ? source : undefined; },
  mapSource() { return mapSource; },
  // 2D · 3D 화면 오른쪽 아래에 얹는다 (지도 고르기 같은 화면 전체 설정). 로봇이 붙어 있을 때만 보인다
  // 2D · 3D 왼쪽 아래 로봇 줄마다 덧붙인다: fn(origin) → { note, tone ('base' | 'same' | 'other'), action: { label, title, run } }
  setViewAppExtra(fn) { viewAppExtra = fn; viewAppsSignature = ''; renderViewApps(); },
  //   mode '3d' = 3D 화면의 점 크기 줄에 (3D 그림의 설정, 로봇이 없어도 보인다)
  addSceneControl(element, mode) { if (mode === '3d') controls3d.prepend(element); else document.getElementById('view-map')?.append(element); renderViewApps(); },
  addOverlay(overlay) {
    if (overlay.key && !(overlay.key in state.settings)) {
      displayDefaults.set(overlay.key, overlay.visible !== false);
      state.settings[overlay.key] = keptOn('displays', overlay.key, overlay.visible !== false);
      addDisplay(overlay.key, overlay.label || overlay.key, overlay.color, overlay.topics);
    }
    if (overlay.key && overlay.tool) viewTools.add('scene', overlay.key, overlay.tool);  // 3D·Map 위쪽 토글 버튼
    overlays.push(overlay);
    return () => { const index = overlays.indexOf(overlay); if (index >= 0) overlays.splice(index, 1); };
  },
  // 지도(2D) 왼쪽 클릭을 받는다: callback({x, y} 지도 좌표, event). null이면 놓는다.
  captureMapClick(callback) { mapCapture = callback || null; },
  // 지도(2D) 누르고 끄는 도구 (예: srf-nav 목표 · Initialpose Estimate): { active() → 지금 받을지, down(world, event), move(world, event),
  //   up(world, event), cancel() (핀치로 끊겼다) }. 반환값을 부르면 뗀다
  addMapTool(tool) {
    mapTools.push(tool);
    return () => { const index = mapTools.indexOf(tool); if (index >= 0) mapTools.splice(index, 1); };
  },
  // 3D 화면 누르고 끄는 도구 (예: srf-nav 의 3D 목표): { active(), down(pointer, event) → true 면 이 끌기를 가져간다 (아니면 orbit · pan),
  //   move(pointer, event), up(pointer, event), cancel() }. pointer = { x, y (화면), onPlane(z) → {x, y} | null, heightAt(x, y) → z | null }
  add3dTool(tool) {
    view3dTools.push(tool);
    return () => { const index = view3dTools.indexOf(tool); if (index >= 0) view3dTools.splice(index, 1); };
  },
  registerTopic,
  receivingText,  // (토픽, 꼬리표) → 큰 메시지가 오는 중이면 '화면으로 40 %'
  topicInfo(name) { return topicCatalog.get(name); },  // { name, kind, qos, source, subscribed } — 게이트웨이가 아는 그대로
  subscribeTopic(name) { return setTopicSubscribed(name, true); },
  unsubscribeTopic(name) { return setTopicSubscribed(name, false); },
  refreshTopics,
  latest: topic,
  rpc,
  onEvent: gateway.onEvent,
  async setParameters(node, parameters) {
    return rpc('params/set', { node, parameters });
  },
  async getParameters(node, names) {
    return rpc('params/get', { node, names });
  },
  async describeParameters(node, names) {  // {descriptors: {name: {type, read_only, description}}}
    return rpc('params/describe', { node, names });
  },
  sendTwist,  // 대상 모두에게 (마지막 인자 to = 꼬리표 목록이면 그들에게)
  // ---- 대상 · 기준 ★ (헤더 왼쪽 대상 고르기 하나 — 패널이 따로 고르지 않는다) ----
  //   targets(): 대상 꼬리표들 "이름#id" · reference(): 기준 ★ (화면 · 한 App 에게만 가는 명령이 그 App 것) · rpcTargets: 대상 모두에게 같은 rpc
  //   noteReferenceOnly('목표'): 대상이 여럿일 때 "→ ★ 에게만" 알림 · 바뀌면 'app-targets' 이벤트 (기준이 바뀌면 'app-reference' 도)
  targets: () => targetOrigins(),
  reference: () => state.focus,
  isTarget: (origin) => targetOrigins().includes(origin),
  setTarget: setTargeted,
  selectAllTargets,
  selectNoTargets,
  targetsText,
  rpcTargets,
  noteReferenceOnly,
  setAppLinks(map) { appLinks = map instanceof Map ? map : new Map(); renderTargetMenu(); },
  sendString,
  addHint(text) { pluginHints.push(text); renderHint(); },  // 2D · 3D 화면 안내 줄 끝에 붙인다 (예: 텔레옵의 'WASD teleop')
  sendJointState,
  // 바이너리 토픽 보내기 (kind = net_protocol Kind 번호, payload = Writer 로 만든 바이트)
  sendBinary,
  sending: gateway.sending,  // 아직 못 나간 바이트 (Infinity = 연결이 없다): 카메라처럼 잇달아 내는 것은 이것이 쌓이면 거른다
  Writer,
  setArmTorque(on) {
    return rpc('arm/set_torque', { on: Boolean(on) }).catch((error) => {
      toast(`arm torque: ${error.message}`);
      return { success: false };
    });
  },
  stopArm() {
    return rpc('arm/stop').catch((error) => {
      toast(`arm stop: ${error.message}`);
      return { success: false };
    });
  },
  resetArm(target) {
    return rpc('arm/reset', { target }).catch((error) => {
      toast(`arm reset: ${error.message}`);
      return { success: false };
    });
  },
  beep(frequency, duration) {
    return rpc('buzzer', {
      frequency: Number(frequency),
      duration: Number(duration),
    }).catch((error) => {
      toast(`buzzer: ${error.message}`);
      return { success: false };
    });
  },
  // 표시들이 준 bounds() 를 모두 담게 2D 뷰를 맞춘다 (지도 load 직후 등)
  fitMap: fitView,
  toast,
  robotPose,
  lookup,
  // frame → 고정 frame (map, 없으면 odom) 에서의 {x, y, yaw}. 2D 표시가 메시지 frame 을 옮길 때 쓴다
  frameTransform,
  frameTransform3d,
  transformPoint,
  yawOf,
  mat4Apply,
  // 프레임 이름: TF 는 자식 이름으로 들어 있어, 부모로만 나오는 뿌리 (map — SLAM · 위치 추정이 map → odom 을 낼 때) 도 넣는다
  tfFrames() {
    const frames = new Set(state.tf.keys());
    for (const entry of state.tf.values()) frames.add(entry.parent);
    return [...frames];
  },
  // 그리기 도우미 (표시의 draw2d · draw3d 안에서 부른다)
  draw: {
    arrow2d: (origin, yaw, length, color, label) => drawYawArrow(origin, yaw, length, color, label),
    grid2d: (message, builder, alpha) => drawGridMessage(message, builder, alpha),  // OccupancyGrid → builder(grid) 캔버스를 바닥에
    grid3d: (message, builder, alpha) => draw3dOccupancyGrid(message, builder, alpha),
    box3d: draw3dBox,
    primitive3d: draw3dPrimitive,  // urdfPrimitives 한 개를 base 변환 {x, y, yaw} 에
    mesh3d: draw3dMesh,  // urdfVisuals · urdfMeshItems 를 base 변환에 ({color: [r, g, b], alpha})
    // 3D 화면의 표시 몇 개 (addOverlay 의 key) 를 자기 캔버스 · 카메라를 가진 탭에도: 켜고 끄기 · 모양은 3D 화면과 같다. frame = 그 카메라가 재는 자리 (평평하게 놓인 base_link …)
    layers3d(ctx, keys, { camera, width, height }, frame) {
      const at = frameTransform(frame);
      if (!at) return;
      const c = Math.cos(at.yaw), s = Math.sin(at.yaw);
      const info = { width, height, camera: { ...camera, yaw: camera.yaw + at.yaw, tx: at.x + c * camera.tx - s * camera.ty, ty: at.y + s * camera.tx + c * camera.ty, tz: (at.z || 0) + (camera.tz || 0) } };
      info.app = state.drawing?.origin ?? state.focus;
      info.drawPoints = (points) => drawPoints(ctx, points, { ...info, pointScale });
      for (const overlay of sortedOverlays('order3d')) if (keys.includes(overlay.key) && state.settings[overlay.key]) overlay.draw3d?.(ctx, info);
    },
  },
  armPoints,
  urdfJointAxes,
  urdfBoxes,
  urdfPrimitives,
  urdfLinkFrames,
  // base_link 기준 링크 4x4 변환 (행 우선). 관절 상태가 반영된다. 없으면 null
  urdfLinkTransform(name) { const transforms = urdfTransforms(); return transforms ? transforms.get(name) || null : null; },
  urdfMeshItems,
  urdfTransforms,
  urdfVisuals,
  urdfPosedLinks,
  urdfArmOrigin,
  urdfWorkspace,
  isArmLink,
  settings: state.settings,
  // 가운데 화면 탭. 로봇 여럿이면 화면 안 (왼쪽 아래) 에 로봇 상자가 저절로 붙는다 —
  //   apps: 'scene' (2D · 3D: 체크 = 그리기 · 이름 = 대상) · 'target' (기본: 이름 = 이 화면이 보일 로봇 · 명령 대상) ·
  //   'none' (로봇 목록 자체를 보이는 탭: Robots · Apps)
  //   closable (기본 true): 탭에 × (닫으면 탭만 숨고 패널은 그대로 — 탭 줄 끝 "+ ▾" 에서 다시 연다). 마지막 남은 보기는 닫지 않는다.
  //   못 닫게 할 때만 closable: false. 열림 · 닫힘은 주소에 남는다 (열쇠 key, 기본 id)
  //   open: false = 처음엔 닫힌 채 ("+ ▾" 에만 — 로봇별 뷰 등). tools: true = 코어 2D · 3D 토글 줄 · [{ label, key }] = 이 뷰만의 토글 줄
  addView({ id, title, apps: appsMode, closable = true, open = true, tools = (id || title) === 'moveit', key }) {
    const viewId = id || title;
    if (!viewId) {
      throw new Error('addView: an id is needed');
    }
    if (viewRegistry.has(viewId)) {
      return viewRegistry.get(viewId);
    }
    const panel = document.createElement('div');
    panel.className = 'view-panel';
    $('view-panels').append(panel);
    const storeKey = key || viewId;
    const view = {
      id: viewId,
      key: storeKey,
      title: title || viewId,
      panel,
      apps: appsMode,
      closable,
      standardOpen: open,
      closed: closable && !keptOn('views', storeKey, open),
      tools,
      activate() { activateView(viewId); },
      open(activate = true) { setViewClosed(view, false); if (activate) activateView(viewId); },
      close() {
        if (!closable) return;
        if (![...viewRegistry.values()].some((other) => other !== view && !other.closed)) { toast(t('srf-viz.common.the_last_view_stays_open')); return; }
        setViewClosed(view, true);
      },
      setTitle(text) { view.title = text; showViewTabs(); },
    };
    if (Array.isArray(tools)) for (const tool of tools) viewTools.add(viewId, tool.key, tool.label);
    viewRegistry.set(viewId, view);
    showViewTabs();
    view.tab = viewTabs.tab(viewId);
    return view;
  },
  // 장면 뷰 (멀티 로봇 ws — 코어 2D · 3D 가 없을 때): 코어 2D (mode 'map') · 3D (mode '3d') 화면을 그리는 탭 "2D 맵" · "3D 맵".
  //   그리는 로봇 = 헤더에서 고른 대상 (기준 ★ = 따라가기). 로봇마다 따로 여는 뷰는 없다. closable · open: addView 와 같다
  addSceneView({ mode, title, closable = true, open = true }) {
    const id = `${mode}@*`;
    if (viewRegistry.has(id)) return viewRegistry.get(id);
    sceneViews.set(id, mode);
    return host.addView({ id, title: title || (mode === '3d' ? t('srf-viz.viewer.3d_map') : t('srf-viz.common.2d_map')), closable, open, tools: true });
  },
  removeView(id) {
    const view = viewRegistry.get(id);
    if (!view) return;
    const sceneMode = sceneViews.get(id);
    if (sceneMode && sceneHolders[sceneMode] === view.panel) moveScene(sceneMode, sceneHomes[sceneMode]);  // 화면을 원래 자리로
    sceneViews.delete(id);
    viewRegistry.delete(id);
    showViewTabs();
    view.panel.remove();
    if (activeView === id) activateNextView();
    scheduleUrlState();
  },
  setReference: setFocusApp,  // 기준 ★ 바꾸기 (대상이 아니면 대상에도)
  // 붙은 App 들: [{ origin: "이름#id", name, id, visible, label }] — 이름이 같아도 id 로 가른다
  apps: () => allApps().map(({ origin, name, id, visible }) => ({ origin, name, id, visible, label: appLabel(origin) })),
  appLabel,
  // 그 App 을 2D · 3D 에 그리나 (왼쪽 Apps 의 체크와 같은 값 — 주소에 남는다)
  setAppVisible(origin, on) {
    const app = apps.get(origin);
    if (!app) return;
    app.visible = !!on;
    saveAppDisplays(app);
    appPanelsBuilt = '';
    renderAppPanels();
  },
  // 표시의 draw2d · draw3d 안: 지금 그리는 로봇 { origin, name, id } (로봇 구분 없는 데이터면 null) — 플러그인이 로봇마다 쌓는 값 (지나온 길 …) 의 열쇠
  drawingApp: () => state.drawing && { origin: state.drawing.origin, name: state.drawing.name, id: state.drawing.id },
  // ---- 다른 플러그인 · 화면 찾기 ----
  //   plugin(name): plugins.json 의 name 으로 { name, title, module (그 플러그인이 export 한 것), api (init 이 돌려준 값),
  //   panel (오른쪽 패널 칸 — 더 붙일 수 있다), tab, activate() }. 아직 안 불렀거나 없으면 null
  plugin(name) { return pluginRegistry.get(name) || null; },
  plugins() { return [...pluginRegistry.values()]; },
  //   requirePlugin(name, why): 모든 플러그인을 부른 뒤 그 플러그인 (없으면 "플러그인을 추가해 주세요" 알림 + null).
  //   init 안에서는 await 하지 말고 .then 으로 (플러그인을 차례로 부르므로 기다리면 멈춘다)
  async requirePlugin(name, why = '') {
    await pluginsReady;
    const found = pluginRegistry.get(name);
    if (!found) toast(t('srf-viz.viewer.this_needs_a_plugin_add', why ? `${name} (${why})` : name));
    return found || null;
  },
  //   view(id): 가운데 화면 탭 { id, tab, panel, activate() } — 코어 2D 는 'map', 3D 는 '3d', 로봇 뷰는 'map@이름#id' · '3d@…'
  view(id) { return viewRegistry.get(id) || null; },  views() { return [...viewRegistry.values()]; },
  controlPanel: () => $('control-panel-panels'),
  // 오른쪽 패널. 맨 위에 "→ ★ robot1(…) +1" 한 줄 (보낼 곳 — 헤더의 대상 고르기). options:
  //   route: 'reference' (기본 — 이 패널의 값 · 버튼은 기준 ★ 로봇 것: 장치 패널) · 'targets' (명령이 대상 모두에게: Teleop · SLAM · Navigation)
  //   routeNote: 줄 끝에 붙일 설명 (예: '목표 · initialpose 는 ★ 에게만') · allApps: true = 줄 없음 (모든 App 을 함께 보이는 패널)
  addPanel(title, options = {}) {
    const section = document.createElement('section');
    section.className = 'panel';
    const heading = document.createElement('h2');
    say(heading, title);
    const bodyElement = document.createElement('div');
    bodyElement.className = 'body';
    section.append(heading, bodyElement);
    (currentPluginView ?? $('control-panel-panels')).append(section);
    enhancePanel(section);
    if (!options.allApps) addRouteLine(bodyElement, options.route === 'targets', options.routeNote || '');
    return bodyElement;
  },
  addRow(parent, left, right) {
    const row = document.createElement('div');
    row.className = 'field';
    const label = document.createElement('label');
    say(label, left);
    const value = document.createElement('div');
    value.className = 'value';
    if (right !== undefined) say(value, right);
    row.append(label, value);
    parent.append(row);
    return value;
  },
};

// 좌 · 우 메뉴 접기 · 펼치기 (헤더 ◧ ◨). 주소의 left=0 · right=0
for (const side of ['left', 'right']) {
  const button = document.getElementById(`toggle-${side}`);
  const apply = (hidden) => {
    document.body.classList.toggle(`hide-${side}`, hidden);
    button?.classList.toggle('off', hidden);
    button?.setAttribute('aria-pressed', String(!hidden));
  };
  let hidden = kept(side)[0] === '0';
  apply(hidden);
  button?.addEventListener('click', () => {
    hidden = !hidden;
    apply(hidden);
    keep({ [side]: hidden ? ['0'] : [] });
  });
}

if (kept('follow')[0] === '0' && $('follow')) $('follow').checked = false;

// 3D 점 크기 배수 (3D 화면의 슬라이더, 주소의 dots). shortcut: WebGL 이 없을 때의 CPU 그리기는 안 따른다
let pointScale = clamp(keptNumbers('dots')[0] ?? 1, 0.25, 4);

// 켜고 끄기는 각 창의 도구 줄 (addOverlay 의 tool) 과 창 안의 App 표에서
function addDisplay(key, label, color, topics = []) {
  displayList.push({ key, label, color, topics });
  renderAppPanels();
}

function updateTopicRow(topicName, kind) {
  if (!topicCatalog.has(topicName)) {
    topicCatalog.set(topicName, { name: topicName, kind, source: 'live', subscribed: true, qos: 'default' });
    topicList.show(topicCatalog.values());
  }
  topicList.arrived(topicName);
  topicWindow.arrived(topicName);
}

function handleFrame(frame) {
  const focused = isFocused(frame.origin);
  if (focused) {
    state.appConnected = true;
    updateAppStatus();
  }
  sharedLatest.set(frame.topic, frame.value);
  const app = frame.origin ? appOf(frame.origin) : null;
  if (app) {
    app.latest.set(frame.topic, frame.value);
    app.at = performance.now();
    let appStats = app.stats.get(frame.topic);
    if (!appStats) app.stats.set(frame.topic, (appStats = { count: 0, countAtTick: 0, hz: 0 }));
    appStats.count += 1;
  }
  let byOrigin = state.latestByOrigin.get(frame.topic);
  if (!byOrigin) state.latestByOrigin.set(frame.topic, (byOrigin = new Map()));
  byOrigin.set(frame.origin, frame.value);
  let stats = state.stats.get(frame.topic);
  if (!stats) {
    stats = { count: 0, last: performance.now(), hz: 0, kind: frame.kind, countAtTick: 0 };
    state.stats.set(frame.topic, stats);
  }
  stats.count += 1;
  stats.kind = frame.kind;
  if (frame.kind === 3 && frame.value) {
    applyTransforms(frame.value.transforms, sharedTf);
    if (app) applyTransforms(frame.value.transforms, app.tf);  // 로봇마다 따로 (로봇마다 odom → base_link 가 있다)
  }
  if (frame.kind === 8) frame.value._canvas = null;
  updateTopicRow(frame.topic, frame.kind);
  emit(frame.topic, frame.value, frame.origin, focused);
}

setInterval(() => {
  const now = performance.now();
  for (const [topicName, stats] of state.stats) {
    const elapsed = (now - stats.last) / 1000;
    if (elapsed >= 0.5) {
      stats.hz = (stats.count - stats.countAtTick) / elapsed;
      stats.countAtTick = stats.count;
      stats.last = now;
      updateTopicRow(topicName, stats.kind);
    }
  }
  if (now - appStatsTick >= 1000) {  // 로봇마다 토픽 Hz (왼쪽 Robots)
    const elapsed = (now - appStatsTick) / 1000;
    appStatsTick = now;
    for (const app of apps.values()) {
      for (const stats of app.stats.values()) {
        stats.hz = (stats.count - stats.countAtTick) / elapsed;
        stats.countAtTick = stats.count;
      }
    }
  }
}, 500);
let appStatsTick = performance.now();

function clearAppData() {
  sharedLatest.clear();
  state.latestByOrigin.clear();
  state.stats.clear();
  sharedTf.clear();
  apps.clear();
  state.latest = state.focus ? appOf(state.focus).latest : sharedLatest;
  state.tf = state.focus ? appOf(state.focus).tf : sharedTf;
  renderAppPanels();
  topicList.show(topicCatalog.values());
  window.dispatchEvent(new CustomEvent('app-offline'));
}

function updateAppStatus() {
  const connected = state.appConnected;
  $('app-dot').className = `dot ${connected ? 'on' : 'off'}`;
  say($('app-text'), connected ? t('srf-viz.viewer.robot_connected') : t('srf-viz.viewer.robot_not_connected'));
  const overlay = $('offline-overlay');
  if (overlay) overlay.hidden = connected;
}
function updateWsStatus() {
  $('ws-dot').className = `dot ${gateway.isOpen() ? 'on' : 'off'}`;
  say($('ws-text'), gateway.isOpen() ? t('srf-viz.viewer.viz_connected') : t('srf-viz.viewer.viz_not_connected'));
}

updateWsStatus();
updateAppStatus();
let connectedBefore = false;
gateway.connect({
  open() {
    updateWsStatus();
    // 재연결 (시뮬레이터 · 게이트웨이가 껐다 켜졌다): 게이트웨이의 topic 등록이 비었을 수 있다 → 플러그인이 등록했던 것을 다시 등록
    if (connectedBefore) for (const params of registeredTopics.values()) rpc('topic/register', params).catch(() => {});
    connectedBefore = true;
    setTimeout(refreshTopics, 0);
  },
  close() {
    state.appConnected = false;
    clearAppData();
    updateWsStatus();
    updateAppStatus();
  },
  app(connected) {
    if (!connected) clearAppData();
    state.appConnected = connected;
    updateAppStatus();
  },
  frame: handleFrame,
  changed: forgetLatest,
  progress: (topicName) => updateTopicRow(topicName, 0),
});

// canvas/view composition: 플러그인(내장 뷰 포함)이 addView로 탭을 만든다.
// 코어가 만들 뷰: 게이트웨이가 알려 준다 (기본 2D · 3D). 없는 뷰는 탭도 그리기도 없다 — 플러그인이 자기 뷰를 만든다 (멀티 로봇 등)
const builtinViews = new Set(await fetch('/builtin_views.json', { cache: 'no-store' }).then((response) => response.json()).catch(() => ['map', '3d']));
const detachedView = () => ({ panel: document.createElement('div') });  // 안 만든 뷰의 자리 (아래 코드가 canvas 를 붙이는 곳 — 화면에는 없다)
const mapView = builtinViews.has('map') ? host.addView({ id: 'map', title: '2D', tools: true }) : detachedView();  // 바닥 그림 (지도 · costmap … 은 플러그인 표시)
const canvas = document.createElement('canvas');
canvas.id = 'scene';
mapView.panel.append(canvas);
const context = canvas.getContext('2d');

const view3d = builtinViews.has('3d') ? host.addView({ id: '3d', title: '3D', tools: true }) : detachedView();
// 코어 2D/3D 화면을 지금 들고 있는 패널 — 로봇 뷰를 열면 그 탭으로 옮긴다 (그리는 것은 하나, 보는 로봇만 바뀐다)
const sceneHomes = { map: mapView.panel, '3d': view3d.panel };
const sceneHolders = { ...sceneHomes };
function moveScene(mode, panel) {
  const from = sceneHolders[mode];
  if (!from || from === panel) return;
  panel.append(...from.childNodes);
  sceneHolders[mode] = panel;
}
const canvas3d = document.createElement('canvas');
canvas3d.id = 'scene3d';
view3d.panel.append(canvas3d);
const context3d = canvas3d.getContext('2d');
const controls3d = document.createElement('div');  // 3D 화면 오른쪽 아래 줄: host.addSceneControl(element, '3d') 의 것들 · 점 크기
controls3d.style.cssText = 'position:absolute;right:8px;bottom:8px;z-index:5;display:flex;flex-wrap:wrap;justify-content:flex-end;gap:4px 14px;max-width:min(100% - 16px, 780px);padding:4px 9px;border-radius:6px;background:rgba(8,11,16,0.82);border:1px solid var(--line);color:var(--muted);font-size:12px';
view3d.panel.append(controls3d);
new ResizeObserver(() => renderViewApps()).observe(controls3d);  // 줄이 커지면 (토픽 칸을 펼침 · 좁은 화면) 지도 고르기 · App 상자를 그 위로 민다
{  // 점 크기
  const wrapper = document.createElement('label');
  wrapper.style.cssText = 'display:flex;align-items:center;gap:6px';
  const slider = Object.assign(document.createElement('input'), { type: 'range', min: '0.25', max: '4', step: '0.25', value: String(pointScale) });
  slider.style.width = '120px';
  const value = document.createElement('span');
  value.textContent = pointScale + '×';
  slider.addEventListener('input', () => {
    pointScale = Number(slider.value);
    value.textContent = pointScale + '×';
  });
  slider.addEventListener('change', () => keep({ dots: pointScale === 1 ? [] : [String(pointScale)] }));
  wrapper.append(say(document.createElement('span'), t('srf-viz.viewer.point_size')), slider, value);
  controls3d.append(wrapper);
}


const view = { cx: 0, cy: 0, scale: 60 };
const camera3d = { yaw: -0.55, pitch: 0.62, distance: 2.4, tx: 0, ty: 0, tz: 0 };  // tz: 보는 점의 높이 (PageUp/PageDown · Shift+휠)
let followedHeight = 0;  // tz 가운데 따라가는 로봇의 높이 몫 (나머지는 손으로 올린 만큼). null: 따라가지 않던 주소로 열었다 — tz 에 이미 들어 있다
const raise3d = (dz) => { camera3d.tz = Math.max(-2, Math.min(15, camera3d.tz + dz)); };
let dragging = false;
let dragged = false;
let dragStart = { x: 0, y: 0 };
let lastPointer = { x: 0, y: 0 };
let activeTool = null;  // 누른 동안 이벤트를 받는 지도 도구 (host.addMapTool)
const mapPointers = new Map();  // 모바일 핀치용 활성 포인터
let mapPinch = null;            // {distance}
let mapPinchLinger = false;     // 핀치가 끝난 뒤 클릭/goal 오발 방지

function resizeCanvas() {
  const ratio = window.devicePixelRatio || 1;
  for (const [element, elementContext] of [[canvas, context], [canvas3d, context3d]]) {
    element.width = Math.max(1, Math.floor(element.clientWidth * ratio));
    element.height = Math.max(1, Math.floor(element.clientHeight * ratio));
    elementContext.setTransform(ratio, 0, 0, ratio, 0, 0);
  }
}
window.addEventListener('resize', resizeCanvas);
resizeCanvas();
// 사이드 패널 스플리터로 stage 폭이 바뀌면 window resize 가 오지 않는다.
// 캔버스 백킹 스토어를 그대로 두면 CSS 가 늘려/줄여서 화면이 찌그러진다.
if (typeof ResizeObserver !== 'undefined') {
  const stageElement = $('stage');
  if (stageElement) new ResizeObserver(() => resizeCanvas()).observe(stageElement);
}
activateView('map');

function screenToWorld(x, y) {
  return {
    x: view.cx + (x - canvas.clientWidth / 2) / view.scale,
    y: view.cy - (y - canvas.clientHeight / 2) / view.scale,
  };
}
let mapSize = null;  // render 동안만: 점마다 DOM 크기를 읽지 않게 (스캔·mesh 는 프레임마다 수천 점)
function worldToScreen(x, y) {
  const width = mapSize ? mapSize.width : canvas.clientWidth;
  const height = mapSize ? mapSize.height : canvas.clientHeight;
  return {
    x: width / 2 + (x - view.cx) * view.scale,
    y: height / 2 - (y - view.cy) * view.scale,
  };
}

// 플러그인이 지도 위에 덧그리기 (2D·3D) · 지도 클릭 받기 (host.addOverlay / host.captureMapClick)
const overlays = [];
let mapCapture = null;
const mapTools = [];
const view3dTools = [];
const mapWorld = (event) => {
  const rect = canvas.getBoundingClientRect();
  return screenToWorld(event.clientX - rect.left, event.clientY - rect.top);
};

canvas.addEventListener('pointerdown', (event) => {
  mapPointers.set(event.pointerId, { x: event.clientX, y: event.clientY });
  try { canvas.setPointerCapture(event.pointerId); } catch (error) { /* 합성 이벤트 */ }
  if (mapPointers.size === 2) {
    // 두 손가락: 핀치 줌 시작. 진행 중이던 waypoint/pan은 취소.
    const [a, b] = [...mapPointers.values()];
    mapPinch = { distance: Math.hypot(a.x - b.x, a.y - b.y) };
    mapPinchLinger = true;
    if (activeTool) { try { activeTool.cancel?.(); } catch (error) { console.error(error); } activeTool = null; }
    dragging = false;
    dragged = true;
    event.preventDefault();
    return;
  }
  if (mapPointers.size > 2) {
    return;
  }
  if (mapCapture && event.button === 0) {  // 플러그인이 클릭을 맡았다 (마커 찍기·구역 그리기)
    const rect = canvas.getBoundingClientRect();
    const world = screenToWorld(event.clientX - rect.left, event.clientY - rect.top);
    try { mapCapture(world, event); } catch (error) { console.error('map click', error); }
    event.preventDefault();
    return;
  }
  const tool = event.button === 0 ? mapTools.find((item) => { try { return item.active?.(); } catch (error) { return false; } }) : null;
  if (tool) {  // 플러그인 도구가 누르기~떼기를 맡는다 (목표 · Initialpose Estimate · 웨이포인트)
    activeTool = tool;
    try { tool.down?.(mapWorld(event), event); } catch (error) { console.error('map tool', error); }
    event.preventDefault();
    return;
  }
  dragging = true;
  dragged = false;
  dragStart = { x: event.clientX, y: event.clientY };
});
canvas.addEventListener('pointermove', (event) => {
  if (mapPointers.has(event.pointerId)) {
    mapPointers.set(event.pointerId, { x: event.clientX, y: event.clientY });
  }
  if (mapPinch && mapPointers.size >= 2) {
    const [a, b] = [...mapPointers.values()];
    const distance = Math.hypot(a.x - b.x, a.y - b.y);
    if (mapPinch.distance > 1 && distance > 1) {
      const rect = canvas.getBoundingClientRect();
      const midX = (a.x + b.x) / 2 - rect.left;
      const midY = (a.y + b.y) / 2 - rect.top;
      const before = screenToWorld(midX, midY);
      view.scale = Math.min(4000, Math.max(5, view.scale * (distance / mapPinch.distance)));
      const after = screenToWorld(midX, midY);
      view.cx += before.x - after.x;
      view.cy += before.y - after.y;
    }
    mapPinch.distance = distance;
    event.preventDefault();
    return;
  }
  const world = screenToWorld(event.clientX - canvas.getBoundingClientRect().left,
                              event.clientY - canvas.getBoundingClientRect().top);
  mapCursor = world;  // 지도 정보 줄 (왼쪽 위 "robot x y z yaw" 옆) 에 보인다
  if (activeTool) {
    try { activeTool.move?.(world, event); } catch (error) { console.error('map tool', error); }
    return;
  }
  if (dragging) {
    const dx = event.clientX - dragStart.x;
    const dy = event.clientY - dragStart.y;
    if (Math.abs(dx) + Math.abs(dy) > 3) dragged = true;
    $('follow').checked = false;  // as in 3D: or the map would slide back
    view.cx -= dx / view.scale;
    view.cy += dy / view.scale;
    dragStart = { x: event.clientX, y: event.clientY };
  }
});
canvas.addEventListener('pointerup', (event) => {
  mapPointers.delete(event.pointerId);
  if (mapPinchLinger) {
    if (mapPointers.size < 2) {
      mapPinch = null;
    }
    if (mapPointers.size === 0) {
      mapPinchLinger = false;
    }
    return;  // 핀치 후에는 클릭/goal/waypoint 처리 안 함
  }
  if (activeTool) {
    const tool = activeTool;
    activeTool = null;
    try { tool.up?.(mapWorld(event), event); } catch (error) { console.error('map tool', error); }
    canvas.focus();
    return;
  }
  dragging = false;
});
canvas.addEventListener('pointercancel', (event) => {
  mapPointers.delete(event.pointerId);
  if (mapPointers.size < 2) {
    mapPinch = null;
  }
  if (mapPointers.size === 0) {
    mapPinchLinger = false;
  }
});
canvas.addEventListener('wheel', (event) => {
  event.preventDefault();
  const rect = canvas.getBoundingClientRect();
  const before = screenToWorld(event.clientX - rect.left, event.clientY - rect.top);
  const factor = event.deltaY < 0 ? 1.15 : 1 / 1.15;
  view.scale = Math.min(4000, Math.max(5, view.scale * factor));
  const after = screenToWorld(event.clientX - rect.left, event.clientY - rect.top);
  view.cx += before.x - after.x;
  view.cy += before.y - after.y;
}, { passive: false });

// 표시들이 준 bounds() 를 모두 담게 2D 뷰를 맞춘다. 아무도 안 주면 원점 · 기본 배율로
function fitView() {
  let box = null;
  for (const overlay of overlays) {
    if (overlay.key && !state.settings[overlay.key]) continue;
    let b = null;
    try { b = overlay.bounds?.(); } catch (error) { console.error('bounds', error); }
    if (!b || ![b.minX, b.minY, b.maxX, b.maxY].every(Number.isFinite)) continue;
    box = box ? { minX: Math.min(box.minX, b.minX), minY: Math.min(box.minY, b.minY), maxX: Math.max(box.maxX, b.maxX), maxY: Math.max(box.maxY, b.maxY) } : { ...b };
  }
  if (!box) {
    view.cx = 0; view.cy = 0; view.scale = 60;
    return;
  }
  view.cx = (box.minX + box.maxX) / 2;
  view.cy = (box.minY + box.maxY) / 2;
  const size = Math.max(box.maxX - box.minX, box.maxY - box.minY, 1);
  view.scale = Math.min(canvas.clientWidth, canvas.clientHeight) / size * 0.9;
  const follow = document.getElementById('follow');
  if (follow) follow.checked = false;
}
$('fit').addEventListener('click', fitView);

function drawGrid() {
  if (!state.settings.grid) return;
  const width = canvas.clientWidth;
  const height = canvas.clientHeight;
  const topLeft = screenToWorld(0, 0);
  const bottomRight = screenToWorld(width, height);
  const minX = Math.min(topLeft.x, bottomRight.x);
  const maxX = Math.max(topLeft.x, bottomRight.x);
  const minY = Math.min(topLeft.y, bottomRight.y);
  const maxY = Math.max(topLeft.y, bottomRight.y);
  let step = 1;
  if (view.scale < 15) step = 5;
  else if (view.scale > 120) step = 0.5;
  if (!Number.isFinite(step) || step <= 0) return;
  context.lineWidth = 1;
  context.strokeStyle = '#141c27';
  context.beginPath();
  for (let x = Math.ceil(minX / step) * step; x <= maxX; x += step) {
    const screen = worldToScreen(x, 0);
    context.moveTo(screen.x, 0);
    context.lineTo(screen.x, height);
  }
  for (let y = Math.ceil(minY / step) * step; y <= maxY; y += step) {
    const screen = worldToScreen(0, y);
    context.moveTo(0, screen.y);
    context.lineTo(width, screen.y);
  }
  context.stroke();
  const origin = worldToScreen(0, 0);
  context.strokeStyle = '#26364a';
  context.beginPath();
  context.moveTo(origin.x - 10, origin.y); context.lineTo(origin.x + 10, origin.y);
  context.moveTo(origin.x, origin.y - 10); context.lineTo(origin.x, origin.y + 10);
  context.stroke();
}

function drawGridMessage(message, builder, alpha) {
  const grid = typeof message === 'string' ? topic(message) : message;
  if (!grid) return;
  const transform = frameTransform(grid.header.frame);
  if (!transform) return;
  const origin = transformPoint(transform, grid.origin.position.x, grid.origin.position.y);
  const originScreen = worldToScreen(origin.x, origin.y);
  context.save();
  context.globalAlpha = alpha;
  context.translate(originScreen.x, originScreen.y);
  context.rotate(-(transform.yaw + yawOf(grid.origin.orientation)));
  context.scale(view.scale, -view.scale);
  context.imageSmoothingEnabled = false;
  const image = builder(grid);
  if (!image) {
    context.restore();
    return;
  }
  context.drawImage(image, 0, 0, grid.width * grid.resolution, grid.height * grid.resolution);
  context.restore();
}

function drawYawArrow(origin, yaw, length, color, label) {
  const tip = { x: origin.x + Math.cos(yaw) * length, y: origin.y - Math.sin(yaw) * length };
  context.strokeStyle = color;
  context.lineWidth = 2;
  context.beginPath();
  context.moveTo(origin.x, origin.y);
  context.lineTo(tip.x, tip.y);
  context.stroke();
  const angle = Math.atan2(tip.y - origin.y, tip.x - origin.x);
  context.beginPath();
  context.moveTo(tip.x, tip.y);
  context.lineTo(tip.x - Math.cos(angle - 0.4) * 7, tip.y - Math.sin(angle - 0.4) * 7);
  context.lineTo(tip.x - Math.cos(angle + 0.4) * 7, tip.y - Math.sin(angle + 0.4) * 7);
  context.closePath();
  context.fillStyle = color;
  context.fill();
  if (label) {
    context.font = '11px system-ui';
    context.fillText(label, tip.x + 6, tip.y - 4);
  }
}

let size3d = null;  // draw3d 동안만: 점마다 DOM 크기를 읽지 않게 (mesh 는 프레임마다 수천 점)
function project3d(x, y, z) {
  const width = size3d ? size3d.width : canvas3d.clientWidth;
  const height = size3d ? size3d.height : canvas3d.clientHeight;
  if (width < 2 || height < 2) return null;
  const dx = x - camera3d.tx;
  const dy = y - camera3d.ty;
  const cy = Math.cos(camera3d.yaw);
  const sy = Math.sin(camera3d.yaw);
  const rx = cy * dx + sy * dy;
  const ry = -sy * dx + cy * dy;
  const cp = Math.cos(camera3d.pitch);
  const sp = Math.sin(camera3d.pitch);
  const dz = z - camera3d.tz;
  const depth = ry * sp - dz * cp + camera3d.distance;
  if (depth <= 0.08) return null;
  const scale = Math.min(width, height) * 0.95 / depth;
  return {
    x: width * 0.5 + rx * scale,
    y: height * 0.56 - (ry * cp + dz * sp) * scale,
    depth,
  };
}

// project3d 의 역: 화면의 한 점이 높이 z 인 수평면과 만나는 곳 · (x, y) 수직선 위에서 그 화면 높이에 오는 z
function pointer3d(event) {
  const rect = canvas3d.getBoundingClientRect();
  const x = event.clientX - rect.left, y = event.clientY - rect.top;
  const k = Math.min(rect.width, rect.height) * 0.95;
  const a = (rect.height * 0.56 - y) / k, b = (x - rect.width * 0.5) / k;
  const cy = Math.cos(camera3d.yaw), sy = Math.sin(camera3d.yaw), cp = Math.cos(camera3d.pitch), sp = Math.sin(camera3d.pitch);
  return {
    x, y,
    onPlane(z) {
      const dz = z - camera3d.tz, den = cp - a * sp;
      if (Math.abs(den) < 1e-6) return null;
      const ry = (a * (camera3d.distance - dz * cp) - dz * sp) / den;
      const depth = ry * sp - dz * cp + camera3d.distance;
      if (depth <= 0.08) return null;  // 지평선 위를 눌렀다
      const rx = b * depth;
      return { x: camera3d.tx + cy * rx - sy * ry, y: camera3d.ty + sy * rx + cy * ry };
    },
    heightAt(px, py) {
      const ry = -sy * (px - camera3d.tx) + cy * (py - camera3d.ty), den = sp + a * cp;
      return Math.abs(den) < 1e-6 ? null : camera3d.tz + (a * (ry * sp + camera3d.distance) - ry * cp) / den;
    },
  };
}

// 2D · 3D 왼쪽 위: 로봇 (base_link, 없으면 base_footprint) 의 map 자리 — 드론은 높이 z 가 여기서만 숫자로 보인다
// 따라갈 · 숫자로 보일 로봇: 보는 로봇, 없으면 그리는 첫 로봇
function followedApp() {
  if (state.focus) return appOf(state.focus);
  return drawnApps()[0] || null;
}
// 로봇 여럿을 같이 그릴 때 로봇 위에 이름표 (같은 이름이면 id 도)
let placedTags = [];  // 이번 그림에 놓은 이름표 (겹치면 위로 올린다)
function drawAppTag(ctx, project) {
  const pose = robotPose();
  if (!pose || !state.drawing) return;
  const projected = project(pose.x, pose.y, robotHeight() + 0.45);
  if (!projected) return;
  const at = { x: projected.x, y: projected.y };
  while (placedTags.some((tag) => Math.abs(tag.x - at.x) < 90 && Math.abs(tag.y - at.y) < 14)) at.y -= 15;
  placedTags.push(at);
  // 기준 ★ = 초록 "★ 이름", 다른 대상 = 굵게 + 테두리 상자, 대상 아님 = 흐리게
  const reference = state.drawing.origin === state.focus;
  const targeted = reference || targetOrigins().includes(state.drawing.origin);
  const text = (reference ? '★ ' : '') + appLabel(state.drawing.origin);
  ctx.font = targeted ? '700 12px system-ui' : '500 12px system-ui';
  if (targeted) {
    const width = ctx.measureText(text).width;
    ctx.lineWidth = 2;
    ctx.strokeStyle = reference ? '#7dffb2' : '#eaf2ff';
    ctx.strokeRect(at.x + 8, at.y - 25, width + 8, 18);
  }
  ctx.lineWidth = 3;
  ctx.strokeStyle = 'rgba(8, 11, 16, 0.85)';
  ctx.strokeText(text, at.x + 12, at.y - 12);
  ctx.fillStyle = reference ? '#7dffb2' : targeted ? '#eaf2ff' : 'rgba(234, 242, 255, 0.6)';
  ctx.fillText(text, at.x + 12, at.y - 12);
}

let mapCursor = null;  // 2D 지도 위 마우스 자리 (world)
function drawAppReadout(ctx, cursor = null) {
  const inMap = lookup('map', 'base_link');  // map → odom 이 없으면 (SLAM idle) odom 자리로, 그렇다고 적는다
  const pose = inMap || lookup('odom', 'base_link') || robotPose();
  const parts = [];
  if (pose) parts.push(`${state.focus ? `★ ${appLabel(state.focus)}` : tr('srf-viz.common.robot_2')}${inMap ? '' : ' (odom)'}  x ${pose.x.toFixed(2)}  y ${pose.y.toFixed(2)}  z ${(pose.z || 0).toFixed(2)} m  yaw ${(pose.yaw * 180 / Math.PI).toFixed(0)}°`);
  if (cursor) parts.push(tr('srf-viz.viewer.cursor', cursor.x.toFixed(2), cursor.y.toFixed(2)));
  if (!parts.length) return;
  const text = parts.join('   ·   ');
  ctx.font = '12px ui-monospace, monospace';
  ctx.fillStyle = 'rgba(10, 14, 20, 0.7)';
  ctx.fillRect(8, 8, ctx.measureText(text).width + 12, 20);  // 화면 왼쪽 위 (탭 · 도구 줄은 화면 밖 위 칸) — 왼쪽 아래는 조작 안내 글이 있다
  ctx.fillStyle = '#c9d4e3';
  ctx.fillText(text, 14, 22);
}

function draw3dGrid() {
  context3d.lineWidth = 1;
  const extent = 5;
  for (let i = -extent; i <= extent; ++i) {
    const a = project3d(i, -extent, 0);
    const b = project3d(i, extent, 0);
    const c = project3d(-extent, i, 0);
    const d = project3d(extent, i, 0);
    context3d.strokeStyle = i === 0 ? '#2a3850' : '#141c27';
    if (a && b) {
      context3d.beginPath();
      context3d.moveTo(a.x, a.y);
      context3d.lineTo(b.x, b.y);
      context3d.stroke();
    }
    if (c && d) {
      context3d.beginPath();
      context3d.moveTo(c.x, c.y);
      context3d.lineTo(d.x, d.y);
      context3d.stroke();
    }
  }
}

function draw3dBox(cx, cy, yaw, width, length, height, color) {
  const c = Math.cos(yaw);
  const s = Math.sin(yaw);
  const corners = [
    [-width / 2, -length / 2], [width / 2, -length / 2],
    [width / 2, length / 2], [-width / 2, length / 2],
  ];
  const bottom = corners.map(([x, y]) => project3d(cx + c * x - s * y, cy + s * x + c * y, 0));
  const top = corners.map(([x, y]) => project3d(cx + c * x - s * y, cy + s * x + c * y, height));
  context3d.strokeStyle = color;
  context3d.lineWidth = 1.5;
  for (let i = 0; i < 4; ++i) {
    const a = bottom[i];
    const b = bottom[(i + 1) % 4];
    const t = top[i];
    if (a && b) {
      context3d.beginPath(); context3d.moveTo(a.x, a.y); context3d.lineTo(b.x, b.y); context3d.stroke();
    }
    if (a && t) {
      context3d.beginPath(); context3d.moveTo(a.x, a.y); context3d.lineTo(t.x, t.y); context3d.stroke();
    }
  }
  context3d.fillStyle = 'rgba(160, 180, 200, 0.18)';
  context3d.beginPath();
  let started = false;
  for (const point of top) {
    if (!point) continue;
    if (!started) { context3d.moveTo(point.x, point.y); started = true; }
    else context3d.lineTo(point.x, point.y);
  }
  if (started) {
    context3d.closePath();
    context3d.fill();
  }
}

function projectBasePoint(point, transform, c, s) {
  return project3d(transform.x + c * point[0] - s * point[1],
                   transform.y + s * point[0] + c * point[1], (transform.z || 0) + point[2]);
}

function draw3dPrimitive(primitive, transform) {
  const c = Math.cos(transform.yaw);
  const s = Math.sin(transform.yaw);
  if (primitive.type === 'box') {
    const edges = [[0, 1], [0, 2], [0, 4], [1, 3], [1, 5], [2, 3], [2, 6], [3, 7],
                   [4, 5], [4, 6], [5, 7], [6, 7]];
    const projected = primitive.corners.map((corner) => projectBasePoint(corner, transform, c, s));
    if (projected.some((point) => point === null)) return;
    context3d.strokeStyle = '#b8c2d2';
    context3d.lineWidth = 1;
    context3d.beginPath();
    for (const [a, b] of edges) {
      context3d.moveTo(projected[a].x, projected[a].y);
      context3d.lineTo(projected[b].x, projected[b].y);
    }
    context3d.stroke();
    context3d.fillStyle = isArmLink(primitive.name)
      ? 'rgba(150, 165, 185, 1.0)' : 'rgba(190, 170, 110, 1.0)';  // 3D는 불투명
    // 8개 코너를 그대로 채우면 자기교차 다각형이 된다. 위쪽 면(1,3,7,5)만 채운다.
    context3d.beginPath();
    context3d.moveTo(projected[1].x, projected[1].y);
    for (const index of [3, 7, 5]) {
      context3d.lineTo(projected[index].x, projected[index].y);
    }
    context3d.closePath();
    context3d.fill();
  } else if (primitive.type === 'cylinder') {
    const segments = 14;
    const top = [];
    const bottom = [];
    for (let i = 0; i < segments; ++i) {
      const angle = (i / segments) * Math.PI * 2;
      const x = Math.cos(angle) * primitive.radius;
      const y = Math.sin(angle) * primitive.radius;
      top.push(projectBasePoint(mat4Apply(primitive.transform, [x, y, primitive.length / 2]), transform, c, s));
      bottom.push(projectBasePoint(mat4Apply(primitive.transform, [x, y, -primitive.length / 2]), transform, c, s));
    }
    if (top.some((point) => point === null) || bottom.some((point) => point === null)) return;
    context3d.strokeStyle = '#b8c2d2';
    context3d.lineWidth = 1;
    context3d.beginPath();
    for (let i = 0; i < segments; ++i) {
      const next = (i + 1) % segments;
      context3d.moveTo(top[i].x, top[i].y); context3d.lineTo(top[next].x, top[next].y);
      context3d.moveTo(bottom[i].x, bottom[i].y); context3d.lineTo(bottom[next].x, bottom[next].y);
      context3d.moveTo(top[i].x, top[i].y); context3d.lineTo(bottom[i].x, bottom[i].y);
    }
    context3d.stroke();
    context3d.fillStyle = 'rgba(190, 170, 110, 1.0)';  // 3D는 불투명
    context3d.beginPath();
    context3d.moveTo(top[0].x, top[0].y);
    for (const point of top.slice(1)) context3d.lineTo(point.x, point.y);
    context3d.closePath();
    context3d.fill();
  } else if (primitive.type === 'sphere') {
    const center = projectBasePoint(primitive.center, transform, c, s);
    if (!center) return;
    const edge = projectBasePoint(
        [primitive.center[0] + primitive.radius, primitive.center[1], primitive.center[2]], transform, c, s);
    const radius = edge ? Math.hypot(edge.x - center.x, edge.y - center.y) : 2;
    context3d.strokeStyle = '#b8c2d2';
    context3d.beginPath();
    context3d.arc(center.x, center.y, Math.max(1, radius), 0, Math.PI * 2);
    context3d.stroke();
  }
}

function draw3dMesh(items, transform, options = {}) {
  const width = size3d ? size3d.width : canvas3d.clientWidth, height = size3d ? size3d.height : canvas3d.clientHeight;
  if (drawParts(context3d, items, { camera: camera3d, width, height }, { ...options, frame: transform })) return;
  // WebGL 이 없다: 성긴 메시를 canvas 로
  const c = Math.cos(transform.yaw);
  const s = Math.sin(transform.yaw);
  const light = [0.35, -0.45, 0.82];
  const alpha = options.alpha ?? 1.0;  // 3D 뷰는 불투명 (겹친 부분이 비쳐 보이지 않게)
  const faces = [];
  for (const item of items) {
    const color = options.color || item.color || [185, 195, 210];
    for (const triangle of item.triangles) {
      const world = [];
      let ok = true;
      for (const vertex of triangle) {
        const local = mat4Apply(item.transform, vertex);
        const x = transform.x + c * local[0] - s * local[1];
        const y = transform.y + s * local[0] + c * local[1];
        const z = (transform.z || 0) + local[2];
        const projected = project3d(x, y, z);
        if (!projected) { ok = false; break; }
        world.push({ x, y, z, projected });
      }
      if (!ok) continue;
      const ux = world[1].x - world[0].x;
      const uy = world[1].y - world[0].y;
      const uz = world[1].z - world[0].z;
      const vx = world[2].x - world[0].x;
      const vy = world[2].y - world[0].y;
      const vz = world[2].z - world[0].z;
      const nx = uy * vz - uz * vy;
      const ny = uz * vx - ux * vz;
      const nz = ux * vy - uy * vx;
      const length = Math.hypot(nx, ny, nz) || 1;
      const dot = (nx / length) * light[0] + (ny / length) * light[1] + (nz / length) * light[2];
      const shade = 0.5 + 0.5 * Math.min(1, Math.abs(dot));
      const area = (world[1].projected.x - world[0].projected.x) * (world[2].projected.y - world[0].projected.y) -
                   (world[2].projected.x - world[0].projected.x) * (world[1].projected.y - world[0].projected.y);
      if (Math.abs(area) < 0.08) continue;
      const depth = (world[0].projected.depth + world[1].projected.depth + world[2].projected.depth) / 3;
      faces.push({ depth, shade, color, points: [world[0].projected, world[1].projected, world[2].projected] });
    }
  }
  faces.sort((a, b) => b.depth - a.depth);
  context3d.lineJoin = 'round';
  const styles = new Map();  // 같은 색 문자열을 면마다 다시 만들지 않는다 (색은 shade 로 몇백 가지뿐)
  for (const face of faces) {
    const [r, g, b] = face.color;
    const key = Math.round(r * face.shade) * 65536 + Math.round(g * face.shade) * 256 + Math.round(b * face.shade);
    let style = styles.get(key);
    if (!style) {
      style = `rgba(${Math.round(r * face.shade)},${Math.round(g * face.shade)},${Math.round(b * face.shade)},${alpha})`;
      styles.set(key, style);
    }
    context3d.fillStyle = style;
    context3d.beginPath();
    context3d.moveTo(face.points[0].x, face.points[0].y);
    context3d.lineTo(face.points[1].x, face.points[1].y);
    context3d.lineTo(face.points[2].x, face.points[2].y);
    context3d.closePath();
    context3d.fill();
  }
}

// 3D 바닥에 occupancy grid/costmap을 그린다. 타일을 두 개의 삼각형으로
// 나눠 각 삼각형에 정확한 affine 변환을 적용한다. 기존에는 타일 하나를
// 평행사변형으로 근사해서 회전 시 타일이 벌어지거나 사라졌다.
function draw3dTriangleTile(image, sx, sy, sw, sh, source, dest, ratio) {
  const [s0, s1, s2] = source;
  const [d0, d1, d2] = dest;
  const den = (s1.x - s0.x) * (s2.y - s0.y) - (s2.x - s0.x) * (s1.y - s0.y);
  if (Math.abs(den) < 1e-6) return;
  const a = ((d1.x - d0.x) * (s2.y - s0.y) - (d2.x - d0.x) * (s1.y - s0.y)) / den;
  const b = ((d1.y - d0.y) * (s2.y - s0.y) - (d2.y - d0.y) * (s1.y - s0.y)) / den;
  const c = ((d2.x - d0.x) * (s1.x - s0.x) - (d1.x - d0.x) * (s2.x - s0.x)) / den;
  const d = ((d2.y - d0.y) * (s1.x - s0.x) - (d1.y - d0.y) * (s2.x - s0.x)) / den;
  const e = d0.x - a * s0.x - c * s0.y;
  const f = d0.y - b * s0.x - d * s0.y;

  // 인접 타일과 0.8px 겹쳐 anti-aliasing/반올림으로 생기는 검은 틈을 가린다.
  const cx = (d0.x + d1.x + d2.x) / 3;
  const cy = (d0.y + d1.y + d2.y) / 3;
  const grow = (point) => {
    const dx = point.x - cx;
    const dy = point.y - cy;
    const length = Math.hypot(dx, dy) || 1;
    return { x: point.x + dx / length * 0.8, y: point.y + dy / length * 0.8 };
  };
  const g0 = grow(d0);
  const g1 = grow(d1);
  const g2 = grow(d2);

  context3d.save();
  context3d.beginPath();
  context3d.moveTo(g0.x, g0.y);
  context3d.lineTo(g1.x, g1.y);
  context3d.lineTo(g2.x, g2.y);
  context3d.closePath();
  context3d.clip();
  context3d.setTransform(a * ratio, b * ratio, c * ratio, d * ratio,
                         e * ratio, f * ratio);
  context3d.drawImage(image, sx, sy, sw, sh, sx, sy, sw, sh);
  context3d.restore();
}

function draw3dOccupancyGrid(message, builder, alpha) {
  const grid = typeof message === 'string' ? topic(message) : message;
  if (!grid || !grid.width || !grid.height || !grid.resolution) return;
  const frame = frameTransform(grid.header.frame);
  if (!frame) return;
  const image = builder(grid);
  if (!image) return;
  const res = grid.resolution;
  const c0 = Math.cos(frame.yaw);
  const s0 = Math.sin(frame.yaw);
  const gx = frame.x + c0 * grid.origin.position.x - s0 * grid.origin.position.y;
  const gy = frame.y + s0 * grid.origin.position.x + c0 * grid.origin.position.y;
  const yaw = frame.yaw + yawOf(grid.origin.orientation);
  const cy = Math.cos(yaw);
  const sy = Math.sin(yaw);
  const world = (px, py) => {
    const wx = px * res;
    const wy = py * res;
    return { x: gx + cy * wx - sy * wy, y: gy + sy * wx + cy * wy };
  };
  const tiles = 24;
  const ratio = window.devicePixelRatio || 1;
  context3d.save();
  context3d.globalAlpha = alpha;
  context3d.imageSmoothingEnabled = false;
  for (let ty = 0; ty < tiles; ++ty) {
    const py0 = Math.floor(ty * grid.height / tiles);
    const py1 = Math.floor((ty + 1) * grid.height / tiles);
    const sh = py1 - py0;
    if (sh <= 0) continue;
    for (let tx = 0; tx < tiles; ++tx) {
      const px0 = Math.floor(tx * grid.width / tiles);
      const px1 = Math.floor((tx + 1) * grid.width / tiles);
      const sw = px1 - px0;
      if (sw <= 0) continue;
      const a = world(px0, py0);
      const b = world(px1, py0);
      const c = world(px0, py1);
      const d = world(px1, py1);
      const p0 = project3d(a.x, a.y, 0.008);
      const p1 = project3d(b.x, b.y, 0.008);
      const p2 = project3d(c.x, c.y, 0.008);
      const p3 = project3d(d.x, d.y, 0.008);
      if (!p0 || !p1 || !p2 || !p3) continue;
      // 카메라 바로 앞을 스치는 타일은 원근이 폭발하므로 건너뛴다.
      if (Math.min(p0.depth, p1.depth, p2.depth, p3.depth) < 0.12) continue;
      const s00 = { x: px0, y: py0 };
      const s10 = { x: px1, y: py0 };
      const s01 = { x: px0, y: py1 };
      const s11 = { x: px1, y: py1 };
      draw3dTriangleTile(image, px0, py0, sw, sh, [s00, s10, s01], [p0, p1, p2], ratio);
      draw3dTriangleTile(image, px0, py0, sw, sh, [s10, s11, s01], [p1, p3, p2], ratio);
    }
  }
  context3d.restore();
}

function draw3d() {
  const width = canvas3d.clientWidth;
  const height = canvas3d.clientHeight;
  if (width < 2 || height < 2) return;
  size3d = { width, height };
  try { draw3dScene(width, height); } finally { size3d = null; }
}

function draw3dScene(width, height) {
  context3d.clearRect(0, 0, width, height);
  if ($('follow').checked) {
    const pose = withApp(followedApp(), robotPose);
    if (pose) {
      camera3d.tx += (pose.x - camera3d.tx) * 0.05;
      camera3d.ty += (pose.y - camera3d.ty) * 0.05;
      const height = withApp(followedApp(), robotHeight), step = (height - (followedHeight ?? height)) * 0.05;
      followedHeight = (followedHeight ?? height) + step;
      raise3d(step);
    }
  }
  draw3dGrid();
  // 표시 (플러그인): order3d (없으면 order) 순서로
  const info = { project3d, camera: camera3d, width, height };
  info.drawPoints = (points) => drawPoints(context3d, points, { ...info, app: state.drawing?.origin, pointScale });
  placedTags = [];
  // 표시마다 모든 로봇 (그 로봇의 값 · tf 로): 지도를 모두 깐 뒤 로봇 모양을 올린다 — 로봇마다 다 그리면 뒤 로봇의 지도가 앞 로봇을 가린다
  const drawn3d = drawnApps();
  for (const overlay of sortedOverlays('order3d')) {
    if (overlay.once) { try { overlay.draw3d?.(context3d, info); } catch (error) { console.error('overlay3d', error); } continue; }
    for (const app of overlayApps(overlay, drawn3d)) withApp(app, () => {
      if (overlay.key && !state.settings[overlay.key]) return;
      try { overlay.draw3d?.(context3d, { ...info, app: app?.origin }); } catch (error) { console.error('overlay3d', error); }
    });
  }
  if (apps.size > 1) for (const app of drawnApps()) withApp(app, () => drawAppTag(context3d, (x, y, z) => project3d(x, y, z)));  // 이름표는 맨 위에 (뒤 로봇의 지도가 가리지 않게)
  withApp(followedApp(), () => drawAppReadout(context3d));
}

// 그리는 순서: 작은 order 먼저 (지도 10 · costmap 20 · 경로 30 · scan 40 · TF 45 · … · 로봇 80). 같으면 더한 순서
function sortedOverlays(field) {
  const rank = (overlay) => overlay[field] ?? overlay.order ?? 60;
  return overlays.map((overlay, index) => ({ overlay, index }))
    .sort((a, b) => rank(a.overlay) - rank(b.overlay) || a.index - b.index)
    .map((item) => item.overlay);
}

let drag3d = false;
let drag3dMode = 'orbit';
let drag3dLast = { x: 0, y: 0 };
const pointers3d = new Map();
let pinch3d = null;
let tool3d = null;  // 이 끌기를 가져간 add3dTool 도구
canvas3d.addEventListener('contextmenu', (event) => event.preventDefault());
canvas3d.addEventListener('pointerdown', (event) => {
  pointers3d.set(event.pointerId, { x: event.clientX, y: event.clientY });
  try { canvas3d.setPointerCapture(event.pointerId); } catch (error) { /* 합성 이벤트 */ }
  if (pointers3d.size === 2) {
    const [a, b] = [...pointers3d.values()];
    pinch3d = {
      distance: Math.hypot(a.x - b.x, a.y - b.y),
      midX: (a.x + b.x) / 2,
      midY: (a.y + b.y) / 2,
    };
    drag3d = false;
    tool3d?.cancel?.();
    tool3d = null;
    event.preventDefault();
    return;
  }
  if (pointers3d.size > 2) {
    return;
  }
  if (event.button === 0) {
    const pointer = pointer3d(event);
    tool3d = view3dTools.find((item) => { try { return item.active?.() && item.down(pointer, event); } catch (error) { console.error(error); return false; } }) || null;
    if (tool3d) return;
  }
  drag3d = true;
  drag3dMode = event.button === 2 || event.shiftKey ? 'pan' : 'orbit';
  drag3dLast = { x: event.clientX, y: event.clientY };
});
canvas3d.addEventListener('pointermove', (event) => {
  if (pointers3d.has(event.pointerId)) {
    pointers3d.set(event.pointerId, { x: event.clientX, y: event.clientY });
  }
  if (pinch3d && pointers3d.size >= 2) {
    const [a, b] = [...pointers3d.values()];
    const distance = Math.hypot(a.x - b.x, a.y - b.y);
    if (pinch3d.distance > 1 && distance > 1) {
      camera3d.distance = Math.max(0.15, Math.min(12.0, camera3d.distance * (pinch3d.distance / distance)));
    }
    pinch3d.distance = distance;
    // 두 손가락 중점 이동 = 화면(맵) pan
    const midX = (a.x + b.x) / 2;
    const midY = (a.y + b.y) / 2;
    if (Number.isFinite(pinch3d.midX) && Number.isFinite(pinch3d.midY)) {
      const dx = midX - pinch3d.midX;
      const dy = midY - pinch3d.midY;
      const step = camera3d.distance * 0.0016;
      const cy = Math.cos(camera3d.yaw);
      const sy = Math.sin(camera3d.yaw);
      camera3d.tx -= (cy * dx + sy * dy) * step;
      camera3d.ty -= (sy * dx - cy * dy) * step;
      const follow = document.getElementById('follow');
      if (follow) follow.checked = false;
    }
    pinch3d.midX = midX;
    pinch3d.midY = midY;
    event.preventDefault();
    return;
  }
  if (tool3d) return void tool3d.move?.(pointer3d(event), event);
  if (!drag3d) return;
  const dx = event.clientX - drag3dLast.x;
  const dy = event.clientY - drag3dLast.y;
  drag3dLast = { x: event.clientX, y: event.clientY };
  if (drag3dMode === 'pan') {
    const step = camera3d.distance * 0.0016;
    const cy = Math.cos(camera3d.yaw);
    const sy = Math.sin(camera3d.yaw);
    camera3d.tx -= (cy * dx + sy * dy) * step;
    camera3d.ty -= (sy * dx - cy * dy) * step;
    $('follow').checked = false;
  } else {
    camera3d.yaw -= dx * 0.008;
    camera3d.pitch = Math.max(0.12, Math.min(1.25, camera3d.pitch - dy * 0.008));
  }
});
canvas3d.addEventListener('pointerup', (event) => {
  pointers3d.delete(event.pointerId);
  if (tool3d) { const tool = tool3d; tool3d = null; tool.up?.(pointer3d(event), event); }
  if (pinch3d) {
    if (pointers3d.size < 2) pinch3d = null;
    drag3d = false;
    return;
  }
  drag3d = false;
});
canvas3d.addEventListener('pointercancel', (event) => {
  pointers3d.delete(event.pointerId);
  tool3d?.cancel?.();
  tool3d = null;
  if (pointers3d.size < 2) pinch3d = null;
  drag3d = false;
});
canvas3d.addEventListener('dblclick', () => {
  camera3d.tx = 0;
  camera3d.ty = 0;
  camera3d.tz = followedHeight = 0;
  camera3d.distance = 2.4;
  camera3d.yaw = -0.55;
  camera3d.pitch = 0.62;
  $('follow').checked = true;
});
canvas3d.addEventListener('wheel', (event) => {
  event.preventDefault();
  if (event.shiftKey) return raise3d((event.deltaY || event.deltaX) < 0 ? 0.25 : -0.25);  // Shift+휠: 보는 점 위 · 아래
  camera3d.distance = Math.max(0.15, Math.min(12.0, camera3d.distance * (event.deltaY < 0 ? 0.9 : 1.1)));
}, { passive: false });

function render() {
  try {
  if (!builtinViews.has('map') && viewMode() !== 'map' && viewMode() !== '3d') {  // 2D 가 없으면 (3D 도 안 보이면) 그릴 것이 없다
    requestAnimationFrame(render);
    return;
  }
  if (!state.appConnected) {
    if (viewMode() === '3d') {
      const width = canvas3d.clientWidth;
      const height = canvas3d.clientHeight;
      if (width >= 2 && height >= 2) {
        context3d.clearRect(0, 0, width, height);
        draw3dGrid();
      }
    } else {
      const width = canvas.clientWidth;
      const height = canvas.clientHeight;
      context.clearRect(0, 0, width, height);
      drawGrid();
    }
    requestAnimationFrame(render);
    return;
  }
  if (viewMode() === '3d') {
    draw3d();
    requestAnimationFrame(render);
    return;
  }
  if (activeView && viewMode() !== 'map') {  // Camera·MoveIt 등 다른 화면: 안 보이는 지도를 그리지 않는다
    requestAnimationFrame(render);
    return;
  }
  if (!Number.isFinite(view.scale) || view.scale <= 0) {
    view.scale = 60;  // 어떤 이유로든 scale이 깨지면 복구
  }
  const width = canvas.clientWidth;
  const height = canvas.clientHeight;
  mapSize = { width, height };
  context.clearRect(0, 0, width, height);
  if ($('follow').checked && !activeTool) {  // a goal keeps the direction that was drawn
    const pose = withApp(followedApp(), robotPose);
    if (pose) {
      view.cx += (pose.x - view.cx) * 0.15;
      view.cy += (pose.y - view.cy) * 0.15;
    }
  }
  drawGrid();
  // 표시 (플러그인): order 순서로 — 지도를 먼저 깔고 costmap · 경로 · 로봇을 위에 (반대면 불투명한 지도가 가린다)
  const info = { worldToScreen, screenToWorld, scale: view.scale, view, width, height };
  placedTags = [];
  // 표시마다 모든 로봇 (그 로봇의 값 · tf 로): 지도를 모두 깐 뒤 경로 · scan · 로봇 모양을 올린다
  const drawn2d = drawnApps();
  for (const overlay of sortedOverlays('order')) {
    if (overlay.once) { try { overlay.draw2d?.(context, info); } catch (error) { console.error('overlay', error); } continue; }
    for (const app of overlayApps(overlay, drawn2d)) withApp(app, () => {
      if (overlay.key && !state.settings[overlay.key]) return;
      try { overlay.draw2d?.(context, info); } catch (error) { console.error('overlay', error); }
    });
  }
  if (apps.size > 1) for (const app of drawnApps()) withApp(app, () => drawAppTag(context, (x, y) => worldToScreen(x, y)));  // 이름표는 맨 위에
  withApp(followedApp(), () => drawAppReadout(context, mapCursor));
  } catch (error) {
    console.error('render', error);
  }
  mapSize = null;
  requestAnimationFrame(render);
}
requestAnimationFrame(render);

canvas.tabIndex = 0;
canvas.focus();
// 모바일에서 버튼을 길게 눌러도 컨텍스트 메뉴/선택이 뜨지 않게 한다.
document.addEventListener('contextmenu', (event) => {
  if (event.target.closest && event.target.closest('button, .view-tab, .view-tool, .btn-row')) {
    event.preventDefault();
  }
});
document.addEventListener('selectstart', (event) => {
  if (event.target.closest && event.target.closest('button, .btn-row')) {
    event.preventDefault();
  }
});

window.addEventListener('keydown', (event) => {
  if (event.target instanceof HTMLInputElement || event.target instanceof HTMLSelectElement ||
      event.target instanceof HTMLTextAreaElement) {
    return;
  }
  const key = event.key.toLowerCase();
  if ((key === 'pageup' || key === 'pagedown') && viewMode() === '3d') {  // 3D: 보는 점을 위 · 아래로 (드론 높이를 본다)
    event.preventDefault();
    raise3d(key === 'pageup' ? 0.5 : -0.5);
    return;
  }
  if ((key === '[' || key === ']') && !event.repeat && !event.ctrlKey && !event.metaKey && !event.altKey) {  // [ ]: 좌 · 우 메뉴 접기 · 펼치기 (Qt · 터미널과 같은 키)
    $(key === '[' ? 'toggle-left' : 'toggle-right').click();
    return;
  }
  if (key === 'f' && !event.repeat && !event.ctrlKey && !event.metaKey && !event.altKey) {  // F: follow robot 켜기 · 끄기
    const follow = $('follow');
    follow.checked = !follow.checked;
    follow.dispatchEvent(new Event('change'));
    return;
  }
});

const pluginRegistry = new Map();  // plugins.json 의 name → host.plugin() 이 돌려주는 것
let resolvePluginsReady = null;
const pluginsReady = new Promise((resolve) => { resolvePluginsReady = resolve; });
async function loadPlugins() {
  await refreshTopics();
  let manifest;
  try {
    manifest = await fetch('/plugins.json', { cache: 'no-store' }).then((response) => response.json());
  } catch (error) {
    toast(`plugins.json: ${error.message}`);
    resolvePluginsReady();
    return;
  }
  const tabs = $('control-panel-tabs');
  const panels = $('control-panel-panels');
  const views = [];
  const activate = (selected) => {
    for (const item of views) {
      const active = item === selected;
      item.tab.classList.toggle('active', active);
      item.view.classList.toggle('active', active);
      item.tab.setAttribute('aria-selected', active ? 'true' : 'false');
    }
    activeControlTab = selected ? selected.tab.dataset.tab : null;
    scheduleUrlState();
  };

  for (const entry of manifest) {
    const label = t(entry.title || entry.name);
    const tab = document.createElement('button');
    tab.type = 'button';
    tab.className = 'plugin-tab';
    tab.dataset.tab = entry.name;
    say(say(tab, label), label, 'title');
    tab.setAttribute('role', 'tab');
    const view = document.createElement('div');
    view.className = 'plugin-view';
    view.setAttribute('role', 'tabpanel');
    tabs.append(tab);
    panels.append(view);

    const previous = currentPluginView;
    const previousPluginEntry = currentPluginEntry;
    currentPluginView = view;
    currentPluginEntry = entry;
    const registered = { name: entry.name, title: label, module: null, api: null, panel: view, tab, activate: () => {} };
    try {
      const module = await import(entry.module);
      registered.module = module;
      const init = module.plugins?.[entry.name] ?? module.init;  // a library is one file with a callback for each of its panels
      if (typeof init === 'function') registered.api = (await init(host, entry)) ?? null;
      else if (module.plugins) console.error(`plugin ${entry.name}: ${entry.module} has no plugins.${entry.name}`);
      pluginRegistry.set(entry.name, registered);
    } catch (error) {
      console.error(`plugin ${entry.name}`, error);
      toast(`plugin ${entry.name}: ${error.message}`);
    } finally {
      currentPluginView = previous;
      currentPluginEntry = previousPluginEntry;
    }

    if (view.childElementCount === 0) {
      tab.remove();
      view.remove();
      registered.panel = registered.tab = null;  // 오른쪽 패널이 없는 플러그인 (표시 · 뷰만)
      continue;
    }
    const item = { tab, view };
    views.push(item);
    registered.activate = () => activate(item);
    tab.addEventListener('click', () => activate(item));
  }
  resolvePluginsReady();

  // 패널이 하나도 없으면 오른쪽 칸을 접는다 (지도 · 3D 가 그 자리까지 쓴다)
  document.body.classList.toggle('no-plugins', views.length === 0);
  window.dispatchEvent(new Event('resize'));
  if (views.length > 0) {
    const requestedTab = kept('tab')[0];
    firstControlTab = views[0].tab.dataset.tab;
    activate(views.find((item) => item.tab.dataset.tab === requestedTab) || views[0]);
  }

  // 플러그인이 만든 view 탭까지 모두 등록된 뒤 요청한 view를 연다.
  const requestedView = kept('view')[0];
  if (requestedView && viewRegistry.has(requestedView)) {
    activateView(requestedView);
  } else if (!activeView) {
    activateNextView();  // 코어 뷰가 없거나 닫혔으면 처음 등록된 열린 뷰
  }
  urlStateReady = true;
  scheduleUrlState();
  await refreshTopics();
  setInterval(refreshTopics, 5000);
  host.app.observeMessage('viz:lang-changed').subscribe(refreshTopics);  // 게이트웨이가 브라우저의 언어로 답하는 글
}


// Qt viz의 QSplitter처럼 좌/우 패널(모바일에선 상하 높이)을 드래그로 조절한다.
// 데스크톱: --left-width/--right-width, 모바일: --stage-height/--right-height.
function installSplitters() {
  const root = document.documentElement;
  const left = $('left');
  const right = $('right');
  const stage = $('stage');
  const handles = [
    { element: $('left-resizer'), mode: 'left' },
    { element: $('right-resizer'), mode: 'right' },
  ].filter((item) => item.element !== null);
  const mobile = window.matchMedia('(max-width: 980px)');
  const setVar = (name, value) => root.style.setProperty(name, `${Math.round(value)}px`);

  for (const handle of handles) {
    handle.element.addEventListener('pointerdown', (event) => {
      if (event.button !== 0) return;
      event.preventDefault();
      const startX = event.clientX;
      const startY = event.clientY;
      const startLeft = left.getBoundingClientRect().width;
      const startRight = right.getBoundingClientRect().width;
      const startStage = stage.getBoundingClientRect().height;
      const startRightHeight = right.getBoundingClientRect().height;
      const isMobile = mobile.matches;
      handle.element.classList.add('dragging');
      document.body.style.userSelect = 'none';
      try { handle.element.setPointerCapture(event.pointerId); } catch (error) { /* synthetic */ }

      const onMove = (moveEvent) => {
        if (isMobile) {
          if (handle.mode === 'right') {
            setVar('--stage-height', clamp(startStage + (moveEvent.clientY - startY),
                                          160, Math.max(200, window.innerHeight * 0.8)));
          } else {
            setVar('--right-height', clamp(startRightHeight + (moveEvent.clientY - startY),
                                           120, Math.max(160, window.innerHeight * 0.8)));
          }
        } else if (handle.mode === 'left') {
          setVar('--left-width', clamp(startLeft + (moveEvent.clientX - startX),
                                       140, Math.max(180, Math.min(560, window.innerWidth * 0.55))));
        } else {
          setVar('--right-width', clamp(startRight - (moveEvent.clientX - startX),
                                        220, Math.max(260, Math.min(700, window.innerWidth * 0.62))));
        }
      };
      const finish = () => {
        handle.element.classList.remove('dragging');
        document.body.style.userSelect = '';
        handle.element.removeEventListener('pointermove', onMove);
        handle.element.removeEventListener('pointerup', finish);
        handle.element.removeEventListener('pointercancel', finish);
      };
      handle.element.addEventListener('pointermove', onMove);
      handle.element.addEventListener('pointerup', finish);
      handle.element.addEventListener('pointercancel', finish);
    });
  }
}

installSplitters();

if (languageProblem) toast(languageProblem, 15000);
for (const section of document.querySelectorAll('#left > .panel')) {
  enhancePanel(section);
}
loadPlugins();

// 카메라 자리 (3D cam3 · 2D cam2) 와 따라가기: 손을 뗀 때 적는다. 따라가는 동안에는 보는 점을 적지 않는다 (로봇이 정한다)
{
  const round = (value) => +value.toFixed(3), home3d = '-0.55,0.62,2.4,0';
  const [yaw, pitch, distance, tz, tx = 0, ty = 0] = keptNumbers('cam3');
  if (tz !== undefined) Object.assign(camera3d, { yaw, pitch: clamp(pitch, 0.12, 1.25), distance: clamp(distance, 0.15, 12), tz: clamp(tz, -2, 15), tx, ty });
  if (tz !== undefined && !$('follow').checked) followedHeight = null;
  const [scale, cx = 0, cy = 0] = keptNumbers('cam2');
  if (scale !== undefined) Object.assign(view, { scale: clamp(scale, 5, 4000), cx, cy });
  const remember = () => {
    const follow = $('follow').checked, at = (x, y) => (follow || (!round(x) && !round(y)) ? [] : [x, y]);
    const three = [camera3d.yaw, camera3d.pitch, camera3d.distance, camera3d.tz - (follow ? followedHeight : 0), ...at(camera3d.tx, camera3d.ty)].map(round).join(',');
    const two = [view.scale, ...at(view.cx, view.cy)].map(round).join(',');
    keep({ follow: follow ? [] : ['0'], cam3: three === home3d ? [] : [three], cam2: two === '60' ? [] : [two] });
  };
  const rememberSoon = throttleTime(remember, 400);  // 휠은 이어서 온다: 묶어서
  window.addEventListener('pagehide', remember);  // 돌리고 바로 새로고침해도 남게
  for (const target of [canvas, canvas3d]) for (const type of ['pointerup', 'pointercancel', 'wheel', 'dblclick']) target.addEventListener(type, rememberSoon);
  $('fit').addEventListener('click', remember);
  $('follow').addEventListener('change', remember);
  window.addEventListener('keyup', (event) => { if (event.key === 'PageUp' || event.key === 'PageDown') remember(); });
}
if (new URLSearchParams(location.search).has('debug')) window.srfViz = { state, apps, host, withApp, robotPose };  // 개발용: ?debug 일 때만 콘솔에서 코어 상태를 본다
