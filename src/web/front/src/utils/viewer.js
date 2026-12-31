import { mat4Apply } from '../draw/mat4.ts';
import { drawPoints } from '../draw/points3d.ts';
import { say, t, tr } from './i18n.ts';
import { jointStateBytes, stringBytes, twistBytes, Writer } from '../messages/index.ts';
import { Urdf } from '../models/Urdf.ts';
import { ActionService } from '../services/ActionService.ts';
import { AppService } from '../services/AppService.ts';
import { GatewayRepository } from '../repositories/GatewayRepository.ts';
import { LanguageService } from '../services/LanguageService.ts';
import { DisplayService } from '../services/DisplayService.ts';
import { DrawingService } from '../services/DrawingService.ts';
import { DrawnAppService } from '../services/DrawnAppService.ts';
import { MapSceneService } from '../services/MapSceneService.ts';
import { OrbitSceneService } from '../services/OrbitSceneService.ts';
import { OverlayService } from '../services/OverlayService.ts';
import { RobotModelService } from '../services/RobotModelService.ts';
import { PluginService } from '../services/PluginService.ts';
import { ServiceService } from '../services/ServiceService.ts';
import { TargetService } from '../services/TargetService.ts';
import { TopicCatalogService } from '../services/TopicCatalogService.ts';
import { TopicService } from '../services/TopicService.ts';
import { NoticeService } from '../services/NoticeService.ts';
import { ViewService } from '../services/ViewService.ts';
import { transformPoint, yawOf } from './geometry.ts';

const $ = (id) => document.getElementById(id);

// ---- 화면 상태는 주소에 (SWC 의 라우터, 플러그인은 host.router): 기본과 다른 것만. 여럿이면 이름을 되풀이한다 (targets=pak&targets=pa23) ----
//   이름은 '무리.무엇' (off.로봇이름). 로봇은 이름으로 적는다 (#id 는 켤 때마다 바뀐다). 값은 남이 준 글이다: 아는 값인지 보고, HTML 로 넣지 않는다
const { router, simpleApplication } = document.querySelector('#app');
const gatewayRepository = simpleApplication.sim(GatewayRepository.SYMBOL);
const appService = simpleApplication.sim(AppService.SYMBOL);
const targetService = simpleApplication.sim(TargetService.SYMBOL);
const languageService = simpleApplication.sim(LanguageService.SYMBOL);
const topicService = simpleApplication.sim(TopicService.SYMBOL);
const serviceService = simpleApplication.sim(ServiceService.SYMBOL);
const topicCatalog = simpleApplication.sim(TopicCatalogService.SYMBOL);
const pluginService = simpleApplication.sim(PluginService.SYMBOL);
const actionService = simpleApplication.sim(ActionService.SYMBOL);
const drawingService = simpleApplication.sim(DrawingService.SYMBOL);
const displayService = simpleApplication.sim(DisplayService.SYMBOL);
const drawnAppService = simpleApplication.sim(DrawnAppService.SYMBOL);
const overlayService = simpleApplication.sim(OverlayService.SYMBOL);
const mapSceneService = simpleApplication.sim(MapSceneService.SYMBOL);
const orbitSceneService = simpleApplication.sim(OrbitSceneService.SYMBOL);
const robotModelService = simpleApplication.sim(RobotModelService.SYMBOL);
const viewService = simpleApplication.sim(ViewService.SYMBOL);
const noticeService = simpleApplication.sim(NoticeService.SYMBOL);
function topic(topicName) {
  return drawingService.state().latest.get(topicName);
}

// 기준 ★ 이 있으면 그 App 에게만. 대상이 이미 붙은 것 (Teleop 탭) 은 그대로
function sendBinary(topicName, kind, payload) {
  const sent = topicService.publish(topicName, kind, payload);
  if (!sent) toast(t('srf-viz.viewer.not_connected_yet_try_again'));
  return sent;
}
// app 을 주면 그 App 에게 (예: 다른 App 의 저장된 지도 읽기), 아니면 기준 ★ 에게
const rpc = (method, params, timeoutMs, app) => serviceService.call(method, params ?? {}, { timeoutMs, app: app ?? targetService.reference() });

const sendJointState = (topicName, names, positions) => sendBinary(topicName, 7, jointStateBytes(names, positions));
const sendString = (topicName, text) => sendBinary(topicName, 2, stringBytes(text));
// lateral (linear.y) · vertical (linear.z) 은 드론 같은 로봇만 쓴다
// 주행 명령은 헤더에서 고른 대상 모두에게 (로봇이 없으면 — 로봇 한 대 직결 — 모두). to: 꼬리표 목록을 주면 그들에게 (전체 정지 · 빠진 대상 세우기)
function sendTwist(topicName, linear, angular, lateral = 0, vertical = 0, to = null) {
  const list = to || targetService.origins();
  if (!list.length && appService.all().length) return false;  // App 이 붙었는데 대상이 아직 없다 (0.5 초 안): 모두에게 몰지 않는다
  return sendBinary(list.length ? [topicName, ...list].join('\0') : topicName, 1, twistBytes({ x: linear, y: lateral, z: vertical }, angular));
}
// ---- 대상 · 기준 ★ (TargetService) 을 화면에 ----
//   대상 모두에게: 텔레옵 · 정지 · 내비 취소 · SLAM 시작/정지 · 지도 load/unload · 충돌 토글 (host.sendTwist · host.rpcTargets).
//   기준에게만: 목표 · initialpose · 경유점 · 경로 미리보기 · 지도 저장/복사 · 장치 패널 (host.rpc · sendBinary)
targetService.drops.subscribe((origins) => sendTwist('cmd_vel_teleop', 0, 0, 0, 0, origins));  // 빠지는 로봇은 세운다
// 대상 모두에게 같은 rpc (차례 없이 동시에). [{ origin, value } | { origin, error }] — 로봇이 없으면 꼬리표 '' 하나 (모두)
function rpcTargets(method, params, timeoutMs) {
  const list = targetService.origins();
  if (!list.length && appService.all().length) return Promise.resolve([{ origin: '', error: new Error(tr('srf-viz.viewer.no_target_yet_try_again')) }]);
  return serviceService.callEach(list.length ? list : [''], method, params, { timeoutMs });
}
// 기준에게만 가는 명령을 보낼 때: 대상이 여럿이면 알린다
function noteReferenceOnly(what) {
  if (targetService.origins().length > 1) toast(t('srf-viz.viewer.only_reference', what, appService.label(targetService.reference())), 4000, true);
}

const toast = (...notice) => noticeService.show(...notice);

export const host = {  // 플러그인마다 자기 이름으로 하는 것 (onTopic · registerTopic · addPanel) 은 plugin/PluginHost.ts 가 더한다
  window,
  references: topicService.references,
  targetChanges: targetService.changes,
  cleared: appService.cleared,
  // 화면에서 고른 것은 주소에: SWC 의 라우터. router.getSearchParams().getAll(이름) · router.replaceUpsertSearchParam({ 이름: 값들 }), [] = 기본값
  router,
  app: document.querySelector('#app'),  // SwcAppInterface: 언어가 바뀌면 app.observeMessage('viz:lang-changed') 로 안다 (t() · say() 로 적은 글은 저절로 바뀐다)
  addOverlay: (overlay) => overlayService.add(overlay),  // 지도 위에 덧그린다 (SrfViz.Overlay)
  setMapSource: (source) => overlayService.setSource(source),
  mapSource: () => overlayService.source(),
  // 2D · 3D 화면 오른쪽 아래에 얹는다 (지도 고르기 같은 화면 전체 설정). 로봇이 붙어 있을 때만 보인다
  // 2D · 3D 왼쪽 아래 로봇 줄마다 덧붙인다: fn(origin) → { note, tone ('base' | 'same' | 'other'), action: { label, title, run } }
  setViewAppExtra(noteOf) { drawnAppService.noteOf = noteOf; },
  //   mode '3d' = 3D 화면의 점 크기 줄에 (3D 그림의 설정, 로봇이 없어도 보인다)
  addSceneControl(element, mode) { if (mode === '3d') $('scene-controls').prepend(element); else $('view-map').add(element); },
  // 지도(2D) 왼쪽 클릭을 받는다: callback({x, y} 지도 좌표, event). null이면 놓는다.
  captureMapClick(callback) { mapSceneService.click = callback; },
  // 지도(2D) 누르고 끄는 도구 (예: srf-nav 목표 · Initialpose Estimate): { active() → 지금 받을지, down(world, event), move(world, event),
  //   up(world, event), cancel() (핀치로 끊겼다) }. 반환값을 부르면 뗀다
  addMapTool: (tool) => mapSceneService.tools.add(tool),
  // 3D 화면 누르고 끄는 도구 (예: srf-nav 의 3D 목표): { active(), down(pointer, event) → true 면 이 끌기를 가져간다 (아니면 orbit · pan),
  //   move(pointer, event), up(pointer, event), cancel() }. pointer = { x, y (화면), onPlane(z) → {x, y} | null, heightAt(x, y) → z | null }
  add3dTool: (tool) => orbitSceneService.tools.add(tool),
  receivingText: (topicName, origin) => topicService.receivingText(topicName, origin),  // (토픽, 꼬리표) → 큰 메시지가 오는 중이면 '화면으로 40 %'
  topicInfo(name) { return topicCatalog.get(name); },  // { name, kind, qos, source, subscribed } — 게이트웨이가 아는 그대로
  subscribeTopic: (name) => topicCatalog.subscribe(name, true),
  unsubscribeTopic: (name) => topicCatalog.subscribe(name, false),
  refreshTopics: () => topicCatalog.refresh(),
  latest: topic,
  rpc,
  onEvent: (name, callback) => actionService.onFeedback(name, callback),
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
  //   noteReferenceOnly('목표'): 대상이 여럿일 때 "→ ★ 에게만" 알림 · 바뀌면 targetChanges (기준이 바뀌면 references 도)
  targets: () => targetService.origins(),
  reference: () => targetService.reference(),
  isTarget: (origin) => targetService.origins().includes(origin),
  setTarget: (origin, on) => targetService.set(origin, on),
  selectAllTargets: () => targetService.all(),
  selectNoTargets: () => targetService.none(),
  targetsText: () => targetService.text(),
  rpcTargets,
  noteReferenceOnly,
  setAppLinks: (links) => appService.measured(links),
  sendString,
  addHint: (text) => viewService.addHint(text),  // 2D · 3D 화면 안내 줄 끝에 붙인다 (예: 텔레옵의 'WASD teleop')
  sendJointState,
  // 바이너리 토픽 보내기 (kind = net_protocol Kind 번호, payload = Writer 로 만든 바이트)
  sendBinary,
  sending: () => gatewayRepository.sending(),  // 아직 못 나간 바이트 (Infinity = 연결이 없다): 카메라처럼 잇달아 내는 것은 이것이 쌓이면 거른다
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
  fitMap: () => mapSceneService.fit(),
  toast,
  robotPose: () => drawingService.state().robotPose(),
  lookup: (target, source) => drawingService.state().tf.lookup(target, source),
  // frame → 고정 frame (map, 없으면 odom) 에서의 {x, y, yaw}. 2D 표시가 메시지 frame 을 옮길 때 쓴다
  frameTransform: (frame) => drawingService.state().frameTransform(frame),
  frameTransform3d: (frame) => drawingService.state().frameTransform3d(frame),
  transformPoint,
  yawOf,
  mat4Apply,
  tfFrames: () => drawingService.state().tf.frames(),
  // 그리기 도우미 (표시의 draw2d · draw3d 안에서 부른다)
  draw: {
    arrow2d: (...shape) => mapSceneService.painter?.arrow(...shape),
    grid2d: (...shape) => mapSceneService.painter?.grid(...shape),  // OccupancyGrid → builder(grid) 캔버스를 바닥에
    grid3d: (...shape) => orbitSceneService.painter?.grid(...shape),
    box3d: (...shape) => orbitSceneService.painter?.box(...shape),
    primitive3d: (...shape) => orbitSceneService.painter?.primitive(...shape),  // urdfPrimitives 한 개를 base 변환 {x, y, yaw} 에
    mesh3d: (...shape) => orbitSceneService.painter?.mesh(...shape),  // urdfVisuals · urdfMeshItems 를 base 변환에 ({color: [r, g, b], alpha})
    // 3D 화면의 표시 몇 개 (addOverlay 의 key) 를 자기 캔버스 · 카메라를 가진 탭에도: 켜고 끄기 · 모양은 3D 화면과 같다. frame = 그 카메라가 재는 자리 (평평하게 놓인 base_link …)
    layers3d(ctx, keys, { camera, width, height }, frame) {
      const at = drawingService.state().frameTransform(frame);
      if (!at) return;
      const c = Math.cos(at.yaw), s = Math.sin(at.yaw);
      const info = { width, height, camera: { ...camera, yaw: camera.yaw + at.yaw, tx: at.x + c * camera.tx - s * camera.ty, ty: at.y + s * camera.tx + c * camera.ty, tz: (at.z || 0) + (camera.tz || 0) } };
      info.app = drawingService.app()?.origin ?? targetService.reference();
      info.drawPoints = (points) => drawPoints(ctx, points, { ...info, pointScale: orbitSceneService.pointScale });
      for (const overlay of overlayService.sorted('order3d')) if (keys.includes(overlay.key) && displayService.settings[overlay.key]) overlay.draw3d?.(ctx, info);
    },
  },
  // 로봇의 모양 (RobotModelService)
  armPoints: () => robotModelService.armPoints(),
  urdfJointAxes: () => robotModelService.jointAxes(),
  urdfBoxes: (filter) => robotModelService.boxes(filter),
  urdfPrimitives: (...which) => robotModelService.primitives(...which),
  urdfLinkFrames: () => robotModelService.linkFrames(),
  urdfLinkTransform: (name) => robotModelService.transforms()?.get(name) ?? null,
  urdfMeshItems: (...which) => robotModelService.meshItems(...which),
  urdfTransforms: (positions) => robotModelService.transforms(positions),
  urdfVisuals: (transforms) => robotModelService.visuals(transforms),
  urdfPosedLinks: (...path) => robotModelService.posedLinks(...path),
  urdfArmOrigin: () => robotModelService.armOrigin(),
  urdfWorkspace: (...reach) => robotModelService.workspace(...reach),
  isArmLink: Urdf.isArmLink,
  settings: displayService.settings,
  // 가운데 화면 탭. 로봇 여럿이면 화면 안 (왼쪽 아래) 에 로봇 상자가 저절로 붙는다 —
  //   apps: 'scene' (2D · 3D: 체크 = 그리기 · 이름 = 대상) · 'target' (기본: 이름 = 이 화면이 보일 로봇 · 명령 대상) ·
  //   'none' (로봇 목록 자체를 보이는 탭: Robots · Apps)
  //   closable (기본 true): 탭에 × (닫으면 탭만 숨고 패널은 그대로 — 탭 줄 끝 "+ ▾" 에서 다시 연다). 마지막 남은 보기는 닫지 않는다.
  //   못 닫게 할 때만 closable: false. 열림 · 닫힘은 주소에 남는다 (열쇠 key, 기본 id)
  //   open: false = 처음엔 닫힌 채 ("+ ▾" 에만 — 로봇별 뷰 등). tools: true = 코어 2D · 3D 토글 줄 · [{ label, key }] = 이 뷰만의 토글 줄
  addView: (options) => viewService.add(options),
  // 장면 뷰 (멀티 로봇 ws — 코어 2D · 3D 가 없을 때): 코어 2D (mode 'map') · 3D (mode '3d') 화면을 그리는 탭 "2D 맵" · "3D 맵".
  //   그리는 로봇 = 헤더에서 고른 대상 (기준 ★ = 따라가기). 로봇마다 따로 여는 뷰는 없다. closable · open: addView 와 같다
  addSceneView: ({ mode, title, closable, open }) => viewService.add({ id: `${mode}@*`, title: title || (mode === '3d' ? t('srf-viz.viewer.3d_map') : t('srf-viz.common.2d_map')), closable, open, tools: true, scene: mode }),
  removeView: (id) => viewService.remove(id),
  setReference: (origin) => targetService.setReference(origin),  // 기준 ★ 바꾸기 (대상이 아니면 대상에도)
  // 붙은 App 들: [{ origin: "이름#id", name, id, visible, label }] — 이름이 같아도 id 로 가른다
  apps: () => appService.all().map(({ origin, name, id, visible }) => ({ origin, name, id, visible, label: appService.label(origin) })),
  appLabel: (origin) => appService.label(origin),
  // 그 App 을 2D · 3D 에 그리나 (왼쪽 Apps 의 체크와 같은 값 — 주소에 남는다)
  setAppVisible(origin, on) {
    const app = appService.get(origin);
    if (!app) return;
    appService.setVisible(app, !!on);
  },
  // 표시의 draw2d · draw3d 안: 지금 그리는 로봇 { origin, name, id } (로봇 구분 없는 데이터면 null) — 플러그인이 로봇마다 쌓는 값 (지나온 길 …) 의 열쇠
  drawingApp() { const app = drawingService.app(); return app && { origin: app.origin, name: app.name, id: app.id }; },
  // ---- 다른 플러그인 · 화면 찾기 ----
  //   plugin(name): plugins.json 의 name 으로 { name, title, module (그 플러그인이 export 한 것), api (PluginDefinition 의 api),
  //   panel (오른쪽 패널 칸 — 더 붙일 수 있다), tab, activate() }. 아직 안 불렀거나 없으면 null
  plugin: (name) => pluginService.find(name),
  plugins: () => pluginService.all(),
  //   requirePlugin(name, why): 모든 플러그인을 부른 뒤 그 플러그인 (없으면 "플러그인을 추가해 주세요" 알림 + null).
  //   플러그인을 만드는 함수 안에서는 await 하지 말고 .then 으로 (플러그인을 차례로 부르므로 기다리면 멈춘다)
  async requirePlugin(name, why = '') {
    await pluginService.loaded;
    const found = pluginService.find(name);
    if (!found) toast(t('srf-viz.viewer.this_needs_a_plugin_add', why ? `${name} (${why})` : name));
    return found;
  },
  //   view(id): 가운데 화면 탭 { id, tab, panel, activate() } — 코어 2D 는 'map', 3D 는 '3d', 로봇 뷰는 'map@이름#id' · '3d@…'
  view: (id) => viewService.get(id) ?? null,
  views: () => viewService.all(),
  controlPanel: () => $('control-panel-panels'),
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

await viewService.start();
viewService.activate('map');

if (languageService.problem()) toast(languageService.problem(), 15000);
if (new URLSearchParams(location.search).has('debug')) window.srfViz = { apps: appService, drawing: drawingService, topics: topicService, host };  // 개발용: ?debug 일 때만 콘솔에서 코어 상태를 본다
