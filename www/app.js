import { decodeMesh, drawParts } from './mesh3d.js';
import { drawPoints } from './points3d.js';
import { urlState } from './url_state.js';
import { language, languageProblem, languageSelect, tr, translatePage } from './i18n.js';
import { parseStl, shapeTriangles, visualColor } from './urdf_mesh.js';

const $ = (id) => document.getElementById(id);
const clamp = (value, min, max) => Math.max(min, Math.min(max, value));
const textDecoder = new TextDecoder();
const textEncoder = new TextEncoder();

const KIND_NAMES = {
  1: 'Twist', 2: 'String', 3: 'TF', 4: 'Scan', 5: 'Imu', 6: 'Odom',
  7: 'JointState', 8: 'Grid', 9: 'Path', 10: 'Diagnostics', 11: 'Log',
  12: 'Pose', 13: 'PoseCov', 14: 'Empty', 15: 'Bool', 17: 'Image', 19: 'MapMarkers', 20: 'DiagnosticStatus', 21: 'PointCloud2', 22: 'NavSatFix', 23: 'CameraInfo', 24: 'Mesh',
};

// 로봇 여럿을 그릴 때 지금 그리는 로봇 (withRobot). 그동안 state.settings[key] 는 그 로봇의 켜고 끄기도 따른다
let drawingRobot = null;
const baseSettings = { grid: true };

const state = {
  ws: null,
  wsOpen: false,
  robotConnected: false,
  latest: new Map(),
  latestByOrigin: new Map(),
  focus: '',                  // 보는 로봇 (App 이름). 비면 모두 (로봇 한 대 ws). 정하면 코어 화면 · 플러그인 · 보내는 명령이 그 로봇 것만  // 토픽 → (낸 App "이름#id" → 최신 값): 로봇 둘이 같은 토픽을 낼 때 가른다. 이 App 안에서 낸 것은 ''
  stats: new Map(),
  subscribers: new Map(),
  tf: new Map(),
  // 표시 켜고 끄기. 코어는 격자만 — 나머지 (지도 · costmap · TF · 로봇 모델 · odom · scan …) 는 플러그인이 host.addOverlay 로 더한다
  //   로봇을 그리는 동안에는 "모든 로봇" 값 && 그 로봇의 값 (왼쪽 Robots 에서 로봇마다 끈 것)
  settings: new Proxy(baseSettings, {
    get(target, key) {
      const value = target[key];
      return value === true && drawingRobot && drawingRobot.settings[key] === false ? false : value;
    },
  }),
};

// 서버가 아는 토픽 카탈로그와 현재 구독 상태. 플러그인이 추가한 토픽도 여기에 합친다.
const topicCatalog = new Map();
const topicEntries = new Map();
let openTopicName = '';
let topicEchoPaused = false;  // 토픽 창의 "마지막 메시지" 멈춤 (읽는 동안 안 바뀌게)
let modalLastUpdate = 0;
const taggedTopics = new Set();
const registeredTopics = new Map();  // 플러그인이 등록한 topic (재연결 때 게이트웨이가 비어 있어도 다시 등록한다)
let topicsSignature = '';
let currentPluginEntry = null;

// ---- 화면 상태는 주소에 (url_state.js, 플러그인은 host.urlState) ----
const displayDefaults = new Map([['grid', true]]);  // 표시 → 처음 값 (기본과 다른 것만 주소에)
state.settings.grid = urlState.flag('displays', 'grid', true);
for (const later of ['off', 'hide', 'topicsoff']) urlState.get(later);  // 로봇이 붙은 뒤에야 읽는 것들: 그 전에 주소에서 사라지지 않게
let activeControlTab = null, firstControlTab = null;
let urlStateReady = false;  // 플러그인을 다 부르고 주소가 말한 탭을 연 뒤
function scheduleUrlState() {
  if (!urlStateReady) return;
  urlState.set('view', activeView);
  urlState.set('tab', activeControlTab === firstControlTab ? null : activeControlTab);
  for (const [key, standard] of displayDefaults) urlState.setFlag('displays', key, state.settings[key], standard);
}

class Reader {
  constructor(buffer, offset = 0) {
    this.view = new DataView(buffer);
    this.offset = offset;
  }
  u8() { const value = this.view.getUint8(this.offset); this.offset += 1; return value; }
  u16() { const value = this.view.getUint16(this.offset, true); this.offset += 2; return value; }
  u32() { const value = this.view.getUint32(this.offset, true); this.offset += 4; return value; }
  f32() { const value = this.view.getFloat32(this.offset, true); this.offset += 4; return value; }
  f64() { const value = this.view.getFloat64(this.offset, true); this.offset += 8; return value; }
  str() {
    let length = this.u16();
    if (length === 0xffff) length = this.u32();  // 65535 바이트부터: 길이 u32 가 뒤따른다 (rpc_codec.hpp)
    const bytes = new Uint8Array(this.view.buffer, this.view.byteOffset + this.offset, length);
    this.offset += length;
    return textDecoder.decode(bytes);
  }
  bytes(length) {
    const value = new Uint8Array(this.view.buffer, this.view.byteOffset + this.offset, length);
    this.offset += length;
    return value;
  }
  remaining() { return this.view.byteLength - this.offset; }
}

class Writer {
  constructor() { this.data = []; }
  u8(value) { this.data.push(value & 0xff); }
  u16(value) { this.data.push(value & 0xff, (value >> 8) & 0xff); }
  u32(value) {
    this.data.push(value & 0xff, (value >> 8) & 0xff, (value >> 16) & 0xff, (value >> 24) & 0xff);
  }
  f64(value) {
    const buffer = new ArrayBuffer(8);
    new DataView(buffer).setFloat64(0, value, true);
    this.data.push(...new Uint8Array(buffer));
  }
  str(value) {
    const bytes = textEncoder.encode(value);
    if (bytes.length < 0xffff) this.u16(bytes.length);
    else { this.u16(0xffff); this.u32(bytes.length); }
    for (const byte of bytes) this.data.push(byte);  // push(...bytes) 는 큰 문자열에서 인자 수 한도에 걸린다
  }
  bytes(value) { this.data.push(...value); }
  result() { return new Uint8Array(this.data); }
}

function readDiagnosticStatus(reader) {
  const level = reader.u8();
  const name = reader.str();
  const message = reader.str();
  const hardware_id = reader.str();
  const values = [];
  const valueCount = reader.u32();
  for (let item = 0; item < valueCount; ++item) {
    values.push({ key: reader.str(), value: reader.str() });
  }
  return { level, name, message, hardware_id, values };
}

function readHeader(reader) {
  return { stamp: reader.f64(), frame: reader.str() };
}
function readPoint(reader) {
  return { x: reader.f64(), y: reader.f64(), z: reader.f64() };
}
function readQuaternion(reader) {
  return { x: reader.f64(), y: reader.f64(), z: reader.f64(), w: reader.f64() };
}
function readPose(reader) {
  return { position: readPoint(reader), orientation: readQuaternion(reader) };
}
function readDoubles(reader, count) {
  const values = new Array(count);
  for (let index = 0; index < count; ++index) values[index] = reader.f64();
  return values;
}
function yawOf(quaternion) {
  const { x, y, z, w } = quaternion;
  return Math.atan2(2 * (w * z + x * y), 1 - 2 * (y * y + z * z));
}

function decodeFrame(buffer) {
  const reader = new Reader(buffer);
  const type = reader.u8();
  const wireTopic = reader.str();
  const nul = wireTopic.indexOf('\0');  // "토픽\0이름#id" — 낸 App (게이트웨이가 원격에서 온 것에 붙인다). 이 App 안에서 낸 것은 이름만
  const topic = nul < 0 ? wireTopic : wireTopic.slice(0, nul);
  const origin = nul < 0 ? '' : wireTopic.slice(nul + 1);
  const kind = reader.u8();
  const id = type === RPC_MESSAGE ? reader.u32() : undefined;
  let value = null;
  switch (kind) {
    case 1: {
      const linear = readPoint(reader);
      const angular = readPoint(reader);
      value = { linear, angular };
      break;
    }
    case 2:
      value = { data: reader.str() };
      break;
    case 3: {
      const count = reader.u32();
      const transforms = [];
      for (let index = 0; index < count; ++index) {
        const header = readHeader(reader);
        const child = reader.str();
        const translation = readPoint(reader);
        const rotation = readQuaternion(reader);
        transforms.push({ header, child, translation, rotation });
      }
      value = { transforms };
      break;
    }
    case 4: {
      const header = readHeader(reader);
      const angle_min = reader.f64();
      const angle_max = reader.f64();
      const angle_increment = reader.f64();
      const range_min = reader.f64();
      const range_max = reader.f64();
      const count = reader.u32();
      const ranges = new Array(count);
      for (let index = 0; index < count; ++index) ranges[index] = reader.f32();
      const intensities = reader.u32();
      reader.bytes(intensities * 4);
      value = { header, angle_min, angle_max, angle_increment, range_min, range_max, ranges };
      break;
    }
    case 17: {
      const header = readHeader(reader);
      const width = reader.u32();
      const height = reader.u32();
      const encoding = reader.str();
      const step = reader.u32();
      const length = reader.u32();
      const data = reader.bytes(length);
      value = { header, width, height, encoding, step, data };
      break;
    }
    case 5: {
      const header = readHeader(reader);
      const orientation = readQuaternion(reader);
      readDoubles(reader, 9);
      const angular = readPoint(reader);
      readDoubles(reader, 9);
      const linear = readPoint(reader);
      readDoubles(reader, 9);
      value = { header, orientation, angular, linear };
      break;
    }
    case 6: {
      const header = readHeader(reader);
      const child = reader.str();
      const pose = readPose(reader);
      readDoubles(reader, 36);
      const linear = readPoint(reader);
      const angular = readPoint(reader);
      readDoubles(reader, 36);
      value = { header, child, pose, linear, angular };
      break;
    }
    case 7: {
      const header = readHeader(reader);
      const count = reader.u32();
      const names = [];
      for (let index = 0; index < count; ++index) names.push(reader.str());
      const positions = readDoubles(reader, reader.u32());
      const velocities = readDoubles(reader, reader.u32());
      const efforts = readDoubles(reader, reader.u32());
      value = { header, names, positions, velocities, efforts };
      break;
    }
    case 8: {
      const header = readHeader(reader);
      const map_load_time = reader.f64();
      const resolution = reader.f64();
      const width = reader.u32();
      const height = reader.u32();
      const origin = readPose(reader);
      const length = reader.u32();
      const data = new Int8Array(reader.bytes(length));
      value = { header, map_load_time, resolution, width, height, origin, data };
      break;
    }
    case 9: {
      const header = readHeader(reader);
      const count = reader.u32();
      const poses = [];
      for (let index = 0; index < count; ++index) {
        const poseHeader = readHeader(reader);
        poses.push({ header: poseHeader, pose: readPose(reader) });
      }
      value = { header, poses };
      break;
    }
    case 10: {
      const header = readHeader(reader);
      const count = reader.u32();
      const status = [];
      for (let index = 0; index < count; ++index) status.push(readDiagnosticStatus(reader));
      value = { header, status };
      break;
    }
    case 21: {  // sensor_msgs/PointCloud2 — data 는 점 point_step 바이트씩 (fields 가 x·y·z·rgb 자리)
      const header = readHeader(reader);
      const height = reader.u32();
      const width = reader.u32();
      const fields = [];
      const fieldCount = reader.u32();
      for (let index = 0; index < fieldCount; ++index) {
        fields.push({ name: reader.str(), offset: reader.u32(), datatype: reader.u8(), count: reader.u32() });
      }
      const is_bigendian = reader.u8() !== 0;
      const point_step = reader.u32();
      const row_step = reader.u32();
      const data = reader.bytes(reader.u32());
      const is_dense = reader.u8() !== 0;
      value = { header, height, width, fields, is_bigendian, point_step, row_step, data, is_dense };
      break;
    }
    case 22: {  // sensor_msgs/NavSatFix — altitude 가 NaN 이면 고도를 모른다
      const header = readHeader(reader);
      const status = { status: (reader.u8() << 24) >> 24, service: reader.u16() };  // status 는 int8 (NO_FIX -1)
      const latitude = reader.f64();
      const longitude = reader.f64();
      const altitude = reader.f64();
      const position_covariance = readDoubles(reader, 9);
      value = { header, status, latitude, longitude, altitude, position_covariance, position_covariance_type: reader.u8() };
      break;
    }
    case 23: {  // sensor_msgs/CameraInfo
      const header = readHeader(reader);
      const height = reader.u32();
      const width = reader.u32();
      const distortion_model = reader.str();
      const d = readDoubles(reader, reader.u32());
      const k = readDoubles(reader, 9);
      const r = readDoubles(reader, 9);
      const p = readDoubles(reader, 12);
      const binning_x = reader.u32();
      const binning_y = reader.u32();
      const roi = { x_offset: reader.u32(), y_offset: reader.u32(), height: reader.u32(), width: reader.u32(), do_rectify: reader.u8() !== 0 };
      value = { header, height, width, distortion_model, d, k, r, p, binning_x, binning_y, roi };
      break;
    }
    case 20:  // diagnostic_msgs/DiagnosticStatus (diagnostics_toplevel_state)
      value = readDiagnosticStatus(reader);
      break;
    case 11: {
      const stamp = reader.f64();
      const level = reader.u8();
      const name = reader.str();
      const message = reader.str();
      const file = reader.str();
      const functionName = reader.str();
      const line = reader.u32();
      value = { stamp, level, name, message, file, function: functionName, line };
      break;
    }
    case 12:
      value = { header: readHeader(reader), pose: readPose(reader) };
      break;
    case 13:
      value = { header: readHeader(reader), pose: readPose(reader), covariance: readDoubles(reader, 36) };
      break;
    case 14:
      value = {};
      break;
    case 19: {  // srf_msgs/MapMarkers (map_marker): 마커(3D 자세) + 구역(polygon·box·sphere)
      const readProperties = () => {
        const count = reader.u32();
        const properties = {};
        for (let index = 0; index < count; ++index) {
          const key = reader.str();
          properties[key] = reader.str();
        }
        return properties;
      };
      const header = readHeader(reader);
      const markers = [];
      const markerCount = reader.u32();
      for (let index = 0; index < markerCount; ++index) {
        markers.push({
          name: reader.str(), kind: reader.str(), frame_id: reader.str(), owner: reader.str(),
          pose: readPose(reader), scale: readPoint(reader), properties: readProperties(),
          lifetime: reader.f64(), persistent: reader.u8() !== 0,
        });
      }
      const zones = [];
      const zoneCount = reader.u32();
      for (let index = 0; index < zoneCount; ++index) {
        const name = reader.str();
        const kind = reader.str();
        const frame_id = reader.str();
        const owner = reader.str();
        const shape = reader.str();
        const pointCount = reader.u32();
        const polygon = [];
        for (let p = 0; p < pointCount; ++p) polygon.push({ x: reader.f64(), y: reader.f64() });
        zones.push({
          name, kind, frame_id, owner, shape, polygon, min_z: reader.f64(), max_z: reader.f64(),
          pose: readPose(reader), size: readPoint(reader), properties: readProperties(),
          lifetime: reader.f64(), persistent: reader.u8() !== 0,
        });
      }
      value = { header, markers, zones };
      break;
    }
    case 15:
      value = { data: reader.u8() !== 0 };
      break;
    case 24:  // nvblox_msgs/Mesh
      value = decodeMesh(reader);
      break;
    default:
      value = null;
  }
  return { type, topic, origin, kind, id, value };
}

function applyTransforms(transforms, into = state.tf) {
  for (const transform of transforms) {
    into.set(transform.child, {
      parent: transform.header.frame,
      x: transform.translation.x,
      y: transform.translation.y,
      z: transform.translation.z,  // 높이 (나는 로봇: base_footprint → base_link). 기울기 (roll · pitch) 는 보지 않는다
      yaw: yawOf(transform.rotation),
      q: transform.rotation,  // 회전 전체 — 기울어진 프레임 (카메라) 의 점을 3D 로 옮길 때 (frameTransform3d)
    });
  }
}

function compose(first, second) {
  const cos = Math.cos(first.yaw);
  const sin = Math.sin(first.yaw);
  return {
    x: first.x + cos * second.x - sin * second.y,
    y: first.y + sin * second.x + cos * second.y,
    z: (first.z || 0) + (second.z || 0),
    yaw: first.yaw + second.yaw,
  };
}

function lookup(target, source, depth = 0) {
  if (target === source) return { x: 0, y: 0, z: 0, yaw: 0 };
  if (depth > 64) return null;
  const link = state.tf.get(source);
  if (!link) return null;
  const parent = lookup(target, link.parent, depth + 1);
  if (!parent) return null;
  return compose(parent, link);
}

function transformPoint(transform, x, y) {
  if (!transform) return { x, y };
  const cos = Math.cos(transform.yaw);
  const sin = Math.sin(transform.yaw);
  return { x: transform.x + cos * x - sin * y, y: transform.y + sin * x + cos * y };
}

// frame → 고정 frame (map, 없으면 frameTransform 처럼 odom) 의 3D 변환 {r: 3×3 행 우선, t: [x, y, z]} — 기울기 (roll · pitch) 도 담는다
function frameTransform3d(frame) {
  const chain = (target) => {
    let r = [1, 0, 0, 0, 1, 0, 0, 0, 1], t = [0, 0, 0], at = frame;
    for (let depth = 0; at !== target; ++depth) {
      const link = state.tf.get(at);
      if (!link || depth > 64) return null;
      const { x: qx, y: qy, z: qz, w: qw } = link.q || { x: 0, y: 0, z: Math.sin(link.yaw / 2), w: Math.cos(link.yaw / 2) };
      const m = [1 - 2 * (qy * qy + qz * qz), 2 * (qx * qy - qz * qw), 2 * (qx * qz + qy * qw),
        2 * (qx * qy + qz * qw), 1 - 2 * (qx * qx + qz * qz), 2 * (qy * qz - qx * qw),
        2 * (qx * qz - qy * qw), 2 * (qy * qz + qx * qw), 1 - 2 * (qx * qx + qy * qy)];
      const nr = [], nt = [];
      for (let i = 0; i < 3; ++i) {  // 부모 ← 자식: m · (r, t) + 그 링크의 자리
        for (let j = 0; j < 3; ++j) nr[i * 3 + j] = m[i * 3] * r[j] + m[i * 3 + 1] * r[3 + j] + m[i * 3 + 2] * r[6 + j];
        nt[i] = m[i * 3] * t[0] + m[i * 3 + 1] * t[1] + m[i * 3 + 2] * t[2] + [link.x, link.y, link.z || 0][i];
      }
      r = nr, t = nt, at = link.parent;
    }
    return { r, t };
  };
  if (!frame) return null;
  const inMap = chain('map');
  if (inMap) return inMap;
  const slam = state.latest.get('slam_status');
  if (slam && slam.data === 'localization') return null;
  return chain('odom');
}

function frameTransform(frame) {
  if (!frame || frame === 'map') return { x: 0, y: 0, z: 0, yaw: 0 };
  const inMap = lookup('map', frame);
  if (inMap) return inMap;
  const slam = state.latest.get('slam_status');
  const mode = slam && typeof slam.data === 'string' ? slam.data : '';
  if (mode === 'localization') {
    // 아직 map→odom이 없다 = 위치를 잡는 중. odom 기준으로 그리면 엉뚱한 곳에 보이므로 숨긴다.
    return null;
  }
  // idle/mapping: map→odom이 없을 때는 odom 기준으로 그린다.
  return lookup('odom', frame);
}

function robotPose() {
  const direct = lookup('map', 'base_footprint');
  if (direct) return direct;
  const odom = state.latest.get('odom');
  if (!odom) return null;
  const pose = {
    x: odom.pose.position.x,
    y: odom.pose.position.y,
    yaw: yawOf(odom.pose.orientation),
  };
  const odomMap = lookup('map', odom.header.frame);
  return odomMap ? compose(odomMap, pose) : pose;
}

// 떠 있는 높이 (드론 · 손에 든 카메라): base_footprint 는 바닥에 남으므로 base_link 로 본다
const robotHeight = () => (lookup('map', 'base_link') || lookup('odom', 'base_link'))?.z || 0;

function rotationY(angle) {
  const c = Math.cos(angle);
  const s = Math.sin(angle);
  return [[c, 0, s], [0, 1, 0], [-s, 0, c]];
}
function rotationZ(angle) {
  const c = Math.cos(angle);
  const s = Math.sin(angle);
  return [[c, -s, 0], [s, c, 0], [0, 0, 1]];
}
function multiply(a, b) {
  const out = [[0, 0, 0], [0, 0, 0], [0, 0, 0]];
  for (let row = 0; row < 3; ++row) {
    for (let column = 0; column < 3; ++column) {
      for (let k = 0; k < 3; ++k) out[row][column] += a[row][k] * b[k][column];
    }
  }
  return out;
}
function applyRotation(matrix, vector) {
  return [
    matrix[0][0] * vector[0] + matrix[0][1] * vector[1] + matrix[0][2] * vector[2],
    matrix[1][0] * vector[0] + matrix[1][1] * vector[1] + matrix[1][2] * vector[2],
    matrix[2][0] * vector[0] + matrix[2][1] * vector[1] + matrix[2][2] * vector[2],
  ];
}

// URDF(turtlebot3_real)의 4축 체인을 joint_states로 순방향 계산한다.
// link1 mount -> joint1(z) -> joint2(y) -> joint3(y) -> joint4(y) -> end.
function armPoints() {
  // 예전 하드코딩 체인(x=0.048...)은 실제 URDF(base_link→link1=-0.092)와 달라
  // Joint Axes가 링크에서 떠 보였다. URDF의 실제 관절 자식 링크 위치를 쓴다.
  const model = urdfModel();
  const transforms = urdfTransforms();
  if (!model || !transforms) return [];
  const points = [];
  for (const name of ['joint1', 'joint2', 'joint3', 'joint4']) {
    const joint = model.joints.find((item) => item.name === name);
    const transform = joint && transforms.get(joint.child);
    if (transform) {
      points.push({ x: transform[0][3], y: transform[1][3], z: transform[2][3] });
    }
  }
  const tip = transforms.get('end_effector_link');
  if (tip) {
    points.push({ x: tip[0][3], y: tip[1][3], z: tip[2][3] });
  }
  return points;
}

// 각 관절의 회전축을 base_link 좌표로 돌려준다.
// (Joint Axes가 전역 XYZ를 그리면 TF와 어긋나 보인다.)
function urdfJointAxes() {
  const model = urdfModel();
  const transforms = urdfTransforms();
  if (!model || !transforms) return [];
  const result = [];
  for (const name of ['joint1', 'joint2', 'joint3', 'joint4']) {
    const joint = model.joints.find((item) => item.name === name);
    const transform = joint && transforms.get(joint.child);
    if (!joint || !transform) continue;
    const axis = joint.axis || [0, 0, 1];
    result.push({
      name,
      point: { x: transform[0][3], y: transform[1][3], z: transform[2][3] },
      axis: {
        x: transform[0][0] * axis[0] + transform[0][1] * axis[1] + transform[0][2] * axis[2],
        y: transform[1][0] * axis[0] + transform[1][1] * axis[1] + transform[1][2] * axis[2],
        z: transform[2][0] * axis[0] + transform[2][1] * axis[1] + transform[2][2] * axis[2],
      },
    });
  }
  return result;
}

function mat4Identity() {
  return [[1, 0, 0, 0], [0, 1, 0, 0], [0, 0, 1, 0], [0, 0, 0, 1]];
}
function mat4Multiply(a, b) {
  const out = [[0, 0, 0, 0], [0, 0, 0, 0], [0, 0, 0, 0], [0, 0, 0, 0]];
  for (let row = 0; row < 4; ++row) {
    for (let column = 0; column < 4; ++column) {
      for (let k = 0; k < 4; ++k) out[row][column] += a[row][k] * b[k][column];
    }
  }
  return out;
}
function mat4Translate(x, y, z) {
  return [[1, 0, 0, x], [0, 1, 0, y], [0, 0, 1, z], [0, 0, 0, 1]];
}
function mat4RotX(angle) {
  const c = Math.cos(angle);
  const s = Math.sin(angle);
  return [[1, 0, 0, 0], [0, c, -s, 0], [0, s, c, 0], [0, 0, 0, 1]];
}
function mat4RotY(angle) {
  const c = Math.cos(angle);
  const s = Math.sin(angle);
  return [[c, 0, s, 0], [0, 1, 0, 0], [-s, 0, c, 0], [0, 0, 0, 1]];
}
function mat4RotZ(angle) {
  const c = Math.cos(angle);
  const s = Math.sin(angle);
  return [[c, -s, 0, 0], [s, c, 0, 0], [0, 0, 1, 0], [0, 0, 0, 1]];
}
function mat4Rpy(roll, pitch, yaw) {
  return mat4Multiply(mat4Multiply(mat4RotZ(yaw), mat4RotY(pitch)), mat4RotX(roll));
}
function mat4RotAxis(axis, angle) {
  const length = Math.hypot(axis[0], axis[1], axis[2]) || 1;
  const x = axis[0] / length;
  const y = axis[1] / length;
  const z = axis[2] / length;
  const c = Math.cos(angle);
  const s = Math.sin(angle);
  const t = 1 - c;
  return [
    [t * x * x + c, t * x * y - s * z, t * x * z + s * y, 0],
    [t * x * y + s * z, t * y * y + c, t * y * z - s * x, 0],
    [t * x * z - s * y, t * y * z + s * x, t * z * z + c, 0],
    [0, 0, 0, 1],
  ];
}
function mat4Apply(matrix, point) {
  return [
    matrix[0][0] * point[0] + matrix[0][1] * point[1] + matrix[0][2] * point[2] + matrix[0][3],
    matrix[1][0] * point[0] + matrix[1][1] * point[1] + matrix[1][2] * point[2] + matrix[1][3],
    matrix[2][0] * point[0] + matrix[2][1] * point[1] + matrix[2][2] * point[2] + matrix[2][3],
  ];
}

let urdfCache = null;
const urdfCaches = new Map();  // URDF 글 → 해석한 것
let urdfSource = '';

function parseUrdfVector(text, fallback) {
  if (!text) return fallback;
  const values = text.trim().split(/\s+/).map(Number);
  return values.length >= fallback.length && values.every(Number.isFinite) ? values : fallback;
}
function parseUrdfOrigin(element) {
  const origin = element.getElementsByTagName('origin')[0];
  return {
    xyz: parseUrdfVector(origin?.getAttribute('xyz'), [0, 0, 0]),
    rpy: parseUrdfVector(origin?.getAttribute('rpy'), [0, 0, 0]),
  };
}
function parseUrdfGeometry(element) {
  const geometry = element.getElementsByTagName('geometry')[0];
  if (!geometry) return { type: 'none' };
  const box = geometry.getElementsByTagName('box')[0];
  if (box) {
    return { type: 'box', size: parseUrdfVector(box.getAttribute('size'), [0.01, 0.01, 0.01]) };
  }
  const cylinder = geometry.getElementsByTagName('cylinder')[0];
  if (cylinder) {
    return {
      type: 'cylinder',
      radius: Number(cylinder.getAttribute('radius') || 0.01),
      length: Number(cylinder.getAttribute('length') || 0.01),
    };
  }
  const sphere = geometry.getElementsByTagName('sphere')[0];
  if (sphere) {
    return { type: 'sphere', radius: Number(sphere.getAttribute('radius') || 0.01) };
  }
  const mesh = geometry.getElementsByTagName('mesh')[0];
  if (mesh) {
    return {
      type: 'mesh',
      filename: mesh.getAttribute('filename') || '',
      scale: parseUrdfVector(mesh.getAttribute('scale'), [1, 1, 1]),
    };
  }
  return { type: 'none' };
}

function urdfModel() {
  const description = state.latest.get('robot_description');
  const text = description?.data;
  if (!text) return null;
  if (urdfCache && urdfSource === text) return urdfCache;
  if (urdfCaches.has(text)) return ((urdfSource = text), (urdfCache = urdfCaches.get(text)));  // 로봇마다 다른 URDF 를 번갈아 그린다
  const document = new DOMParser().parseFromString(text, 'text/xml');
  const clean = (value) => String(value || '').replace(/\$\{namespace\}/g, '');
  const materials = new Map();
  for (const material of document.getElementsByTagName('material')) {  // 이름만 적힌 것은 다른 곳의 같은 이름을 가리킨다
    const rgba = material.getElementsByTagName('color')[0]?.getAttribute('rgba');
    if (rgba) materials.set(clean(material.getAttribute('name')), parseUrdfVector(rgba, [0.7, 0.7, 0.7]).slice(0, 3));
  }
  const links = new Map();
  for (const link of document.getElementsByTagName('link')) {
    const name = clean(link.getAttribute('name'));
    const collect = (tag) => {
      const result = [];
      for (const item of link.getElementsByTagName(tag)) {
        const material = item.getElementsByTagName('material')[0];
        result.push({ origin: parseUrdfOrigin(item), color: visualColor(name, materials.get(clean(material?.getAttribute('name')))), ...parseUrdfGeometry(item) });
      }
      return result;
    };
    links.set(name, { collisions: collect('collision'), visuals: collect('visual') });
  }
  const joints = [];
  for (const joint of document.getElementsByTagName('joint')) {
    const parent = clean(joint.getElementsByTagName('parent')[0]?.getAttribute('link'));
    const child = clean(joint.getElementsByTagName('child')[0]?.getAttribute('link'));
    // ros2_control/<joint> 설정 블록에도 <joint name="joint1"> 가 있다.
    // parent/child 가 없는 것은 URDF 관절이 아니므로 버린다. (관절 한계 오염 방지)
    if (!parent || !child) continue;
    const mimicElement = joint.getElementsByTagName('mimic')[0];
    joints.push({
      name: clean(joint.getAttribute('name')),
      type: joint.getAttribute('type') || 'fixed',
      parent,
      child,
      origin: parseUrdfOrigin(joint),
      axis: parseUrdfVector(joint.getElementsByTagName('axis')[0]?.getAttribute('xyz'), [0, 0, 1]),
      lower: Number(joint.getElementsByTagName('limit')[0]?.getAttribute('lower') ?? -Math.PI),
      upper: Number(joint.getElementsByTagName('limit')[0]?.getAttribute('upper') ?? Math.PI),
      mimic: mimicElement ? clean(mimicElement.getAttribute('joint')) : null,
      multiplier: Number(mimicElement?.getAttribute('multiplier') || 1),
    });
  }
  urdfSource = text;
  urdfCache = { links, joints };
  if (urdfCaches.size > 8) urdfCaches.clear();
  urdfCaches.set(text, urdfCache);
  return urdfCache;
}

function urdfTransforms(overrides = null) {
  const model = urdfModel();
  if (!model) return null;
  const positions = new Map();
  if (overrides) {
    for (const [name, value] of overrides) positions.set(name, value);
  } else {
    const message = state.latest.get('joint_states');
    if (message && Array.isArray(message.names) && Array.isArray(message.positions)) {
      for (let i = 0; i < message.names.length && i < message.positions.length; ++i) {
        positions.set(message.names[i], message.positions[i]);
      }
    }
  }
  const byParent = new Map();
  for (const joint of model.joints) {
    if (!joint.parent || !joint.child) continue;
    if (!byParent.has(joint.parent)) byParent.set(joint.parent, []);
    byParent.get(joint.parent).push(joint);
  }
  const transforms = new Map();
  const visit = (link, transform, depth) => {
    if (depth > 64 || transforms.has(link)) return;
    transforms.set(link, transform);
    for (const joint of byParent.get(link) || []) {
      let position = positions.get(joint.name);
      if (!Number.isFinite(position)) {
        position = joint.mimic ? (positions.get(joint.mimic) || 0) * joint.multiplier : 0;
      }
      let local = mat4Multiply(
          mat4Translate(joint.origin.xyz[0], joint.origin.xyz[1], joint.origin.xyz[2]),
          mat4Rpy(joint.origin.rpy[0], joint.origin.rpy[1], joint.origin.rpy[2]));
      if (joint.type === 'revolute' || joint.type === 'continuous') {
        local = mat4Multiply(local, mat4RotAxis(joint.axis, position));
      } else if (joint.type === 'prismatic') {
        local = mat4Multiply(local, mat4Translate(
            joint.axis[0] * position, joint.axis[1] * position, joint.axis[2] * position));
      }
      visit(joint.child, mat4Multiply(transform, local), depth + 1);
    }
  };
  visit('base_link', mat4Identity(), 0);
  return transforms;
}

function urdfLinkFrames() {
  const transforms = urdfTransforms();
  if (!transforms) return [];
  const frames = [];
  for (const [name, transform] of transforms) {
    frames.push({ name, point: mat4Apply(transform, [0, 0, 0]) });
  }
  return frames;
}

// URDF 메시 (STL): 파일마다 한 번만 받고 모든 화면이 같이 쓴다. 못 읽은 것은 error 에 까닭을 남기고 화면에 적는다 (noteMeshErrors)
const stlCache = new Map();

// package://<패키지>/<경로> → /package/<패키지>/<경로> — 서버가 viz App 의 packages 표 (app.yaml) 로 푼다
function packageMeshUrl(filename) {
  const match = /^package:\/\/([^/]+)\/(.+)$/.exec(filename || '');
  return match ? `/package/${match[1]}/${match[2]}` : '';
}

function loadStlMesh(item) {
  const url = packageMeshUrl(item.filename);
  const key = `${item.filename}|${item.scale.join(',')}`;
  let entry = stlCache.get(key);
  if (!entry) {
    entry = { filename: item.filename, triangles: [], error: '' };
    stlCache.set(key, entry);
    (async () => {
      if (!url) throw new Error('not package://<package>/<path>');
      const response = await fetch(url);
      if (!response.ok) throw new Error(tr('%s: check that the package is in packages of the app.yaml of viz and that the file exists', response.status));
      entry.triangles = parseStl(await response.arrayBuffer(), item.scale);
    })().catch((error) => { entry.error = error.message; }).then(noteMeshErrors);
  }
  return entry;
}

// 못 읽은 메시를 화면 아래에 한 줄로 (누르면 다시 받는다)
function noteMeshErrors() {
  const failed = [...stlCache].filter(([, entry]) => entry.error);
  const note = $('mesh-note');
  note.hidden = failed.length === 0;
  if (failed.length === 0) return;
  const lines = failed.map(([, entry]) => `${entry.filename}: ${entry.error}`);
  note.textContent = tr('Robot meshes not loaded, drawn as boxes: %s. %s · click to retry', failed.length, lines[0]);
  note.title = lines.join('\n');
  note.onclick = () => { for (const [key] of failed) stlCache.delete(key); note.hidden = true; };
}

function urdfItemTransform(linkTransform, item) {
  return mat4Multiply(linkTransform, mat4Multiply(mat4Translate(...item.origin.xyz), mat4Rpy(...item.origin.rpy)));
}

// 로봇의 겉모습: visual 마다 메시면 그 메시, 아니면 그 도형 — 모두 삼각형 { name, transform (base_link 기준), triangles }. 2D · 3D · MoveIt 이 이것을 그린다.
//   메시를 아직 못 받았거나 못 읽었으면 그 링크의 충돌 도형, 그것도 없으면 3 cm 상자.
//   transforms: 링크 → 변환 (기본: 지금 관절값). 거기 있는 링크만 그린다
function urdfVisuals(transforms = urdfTransforms()) {
  const model = urdfModel();
  if (!model || !transforms) return [];
  const items = [];
  for (const [name, linkTransform] of transforms) {
    const link = model.links.get(name);
    if (!link) continue;
    const add = (item, triangles, color = item.color) => items.push({ name, transform: urdfItemTransform(linkTransform, item), triangles, color });
    const addShape = (item, color) => add(item, item.triangles ??= shapeTriangles(item), color);
    let missing = null;
    for (const item of link.visuals) {
      if (item.type === 'none') continue;
      if (item.type !== 'mesh') { addShape(item); continue; }
      const { triangles } = loadStlMesh(item);
      if (triangles.length > 0) add(item, triangles); else missing = item;
    }
    if (!missing) continue;
    const shapes = link.collisions.filter((item) => item.type !== 'none' && item.type !== 'mesh');
    if (shapes.length > 0) shapes.forEach((item) => addShape(item, missing.color));
    else add(missing, shapeTriangles({ type: 'box', size: [0.03, 0.03, 0.03] }));
  }
  return items;
}

// 팔의 다른 자세 (moveit_arm: base → 팔 끝 사슬의 링크 자세들) 로 옮긴 링크 변환 — 지금 자세와 다른 링크만. 사슬에 매달린 링크 (그리퍼 · 손목 카메라) 도 따라간다
function urdfPosedLinks(path, tip = 'end_effector_link') {
  const model = urdfModel();
  const now = urdfTransforms();
  if (!model || !now) return new Map();
  const chain = [];
  for (let joint = model.joints.find((item) => item.child === tip); joint; joint = model.joints.find((item) => item.child === joint.parent)) {
    chain.unshift(joint.child);
    if (joint.parent === path.header.frame) break;
  }
  const posed = new Map();
  if (chain.length !== path.poses.length) return posed;  // 다른 로봇 · 다른 사슬의 메시지
  path.poses.forEach(({ pose: { position: p, orientation: q } }, i) => posed.set(chain[i], [
    [1 - 2 * (q.y * q.y + q.z * q.z), 2 * (q.x * q.y - q.z * q.w), 2 * (q.x * q.z + q.y * q.w), p.x],
    [2 * (q.x * q.y + q.z * q.w), 1 - 2 * (q.x * q.x + q.z * q.z), 2 * (q.y * q.z - q.x * q.w), p.y],
    [2 * (q.x * q.z - q.y * q.w), 2 * (q.y * q.z + q.x * q.w), 1 - 2 * (q.x * q.x + q.y * q.y), p.z],
    [0, 0, 0, 1],
  ]));
  for (const [name, transform] of now) {  // 부모가 먼저 나온다
    if (posed.has(name)) continue;
    const joint = model.joints.find((item) => item.child === name);
    if (!joint || !posed.has(joint.parent)) continue;
    const m = now.get(joint.parent);  // 부모 → 이 링크 (지금 관절값) 를 옮긴 부모에 붙인다
    const inverse = [0, 1, 2].map((r) => [m[0][r], m[1][r], m[2][r], -(m[0][r] * m[0][3] + m[1][r] * m[1][3] + m[2][r] * m[2][3])]);
    posed.set(name, mat4Multiply(posed.get(joint.parent), mat4Multiply([...inverse, [0, 0, 0, 1]], transform)));
  }
  for (const [name, transform] of posed) {
    if ([0, 1, 2].every((r) => [0, 1, 2, 3].every((c) => Math.abs(transform[r][c] - now.get(name)[r][c]) < 0.003))) posed.delete(name);
  }
  return posed;
}

// 링크의 mesh visual/collision 을 base_link 기준 변환과 함께 모은다. 로딩 전/실패면 빈 배열.
// joint1 회전축의 base_link 좌표 (URDF 고정 링크 오프셋 포함).
// MoveIt 목표 yaw와 접근 가능 공간 평면을 IK와 같은 기준으로 맞춘다.
function urdfArmOrigin() {
  const fallback = { x: -0.08, y: 0.0, z: 0.108 };
  const model = urdfModel();
  if (!model) return fallback;
  const joint1 = model.joints.find((joint) => joint.name === 'joint1');
  if (!joint1 || !joint1.child) return fallback;
  const transforms = urdfTransforms(new Map());
  const transform = transforms && transforms.get(joint1.child);
  if (!transform) return fallback;
  return { x: transform[0][3], y: transform[1][3], z: transform[2][3] };
}

function urdfWorkspace(pitch, q1 = 0, steps = 14) {
  const model = urdfModel();
  if (!model) return [];
  const limits = new Map();
  for (const joint of model.joints) {
    if (!/^joint[1-4]$/.test(joint.name)) continue;
    const lower = Number.isFinite(joint.lower) ? joint.lower : -Math.PI;
    const upper = Number.isFinite(joint.upper) ? joint.upper : Math.PI;
    limits.set(joint.name, [Math.min(lower, upper), Math.max(lower, upper)]);
  }
  if (limits.size < 4) return [];
  const desired = Math.max(-1.5, Math.min(1.5, Number(pitch) || 0));
  const q1Limits = limits.get('joint1');
  const q1Value = Math.max(q1Limits[0], Math.min(q1Limits[1], Number(q1) || 0));
  const [q2a, q2b] = limits.get('joint2');
  const [q3a, q3b] = limits.get('joint3');
  const [q4a, q4b] = limits.get('joint4');
  const n = Math.max(8, Math.min(20, steps));
  const points = [];
  const position = new Map([['joint1', q1Value]]);
  for (let i = 0; i <= n; ++i) {
    const q2 = q2a + (q2b - q2a) * i / n;
    for (let j = 0; j <= n; ++j) {
      const q3 = q3a + (q3b - q3a) * j / n;
      for (let k = 0; k <= n; ++k) {
        const q4 = q4a + (q4b - q4a) * k / n;
        position.set('joint2', q2);
        position.set('joint3', q3);
        position.set('joint4', q4);
        const transforms = urdfTransforms(position);
        const tip = transforms && transforms.get('end_effector_link');
        if (!tip) continue;
        const axisZ = Math.max(-1, Math.min(1, tip[2][0]));
        const toolPitch = -Math.asin(axisZ);
        if (Math.abs(toolPitch - desired) > 0.05) continue;
        // pitch_down은 asin이라 뒤집힌 자세(도구가 뒤를 봄)도 같은 값이 된다.
        // 실제 목표는 도구 +x가 q1 반경 방향을 보는 해만 인정한다.
        const forward = tip[0][0] * Math.cos(q1Value) + tip[1][0] * Math.sin(q1Value);
        if (forward <= 0.05) continue;
        if (tip[2][3] < 0.02) continue;  // 바닥 아래/베이스에 박히는 점은 공간이 아니다
        points.push([tip[0][3], tip[1][3], tip[2][3]]);
      }
    }
  }
  return points;
}

function urdfMeshItems(filter, useVisual = true) {
  const model = urdfModel();
  const transforms = urdfTransforms();
  if (!model || !transforms) return [];
  const items = [];
  for (const [name, link] of model.links) {
    if (filter && !filter(name)) continue;
    const linkTransform = transforms.get(name);
    if (!linkTransform) continue;
    const source = useVisual ? link.visuals : link.collisions;
    for (const item of source) {
      if (item.type !== 'mesh' || !item.filename) continue;
      const entry = loadStlMesh(item);
      if (!entry || entry.triangles.length === 0) continue;
      const transform = urdfItemTransform(linkTransform, item);
      items.push({ name, transform, triangles: entry.triangles });
    }
  }
  return items;
}

function urdfPrimitives(filter, useVisual = false) {
  const model = urdfModel();
  const transforms = urdfTransforms();
  if (!model || !transforms) return [];
  const primitives = [];
  for (const [name, link] of model.links) {
    if (filter && !filter(name)) continue;
    const linkTransform = transforms.get(name);
    if (!linkTransform) continue;
    const visual = link.visuals.some((item) => item.type !== 'mesh' && item.type !== 'none');
    const source = useVisual && visual ? link.visuals : link.collisions;
    for (const item of source) {
      if (item.type === 'none' || item.type === 'mesh') continue;
      const transform = urdfItemTransform(linkTransform, item);
      if (item.type === 'box') {
        const half = item.size.map((value) => Math.max(0.001, value * 0.5));
        const corners = [];
        for (const sx of [-1, 1]) {
          for (const sy of [-1, 1]) {
            for (const sz of [-1, 1]) {
              corners.push(mat4Apply(transform, [sx * half[0], sy * half[1], sz * half[2]]));
            }
          }
        }
        primitives.push({ name, type: 'box', corners });
      } else if (item.type === 'cylinder') {
        primitives.push({
          name, type: 'cylinder', transform,
          radius: Math.max(0.002, item.radius), length: Math.max(0.002, item.length),
        });
      } else if (item.type === 'sphere') {
        primitives.push({
          name, type: 'sphere', center: mat4Apply(transform, [0, 0, 0]),
          radius: Math.max(0.002, item.radius),
        });
      }
    }
  }
  return primitives;
}

function urdfBoxes(filter) {
  return urdfPrimitives(filter, false).filter((item) => item.type === 'box');
}

function isArmLink(name) {
  return name === 'end_effector_link' || /^link[1-5]$/.test(name) || name.startsWith('gripper');
}

function topic(topicName) {
  return state.latest.get(topicName);
}

function body(topicName, kind, payload) {
  const writer = new Writer();
  writer.u8(2);
  writer.str(topicName);
  writer.u8(kind);
  writer.bytes(payload);
  return writer.result();
}

const sendOutbox = [];
const textOutbox = [];
let rpcSequence = 0;
const rpcPending = new Map();
const eventHandlers = new Map();

function sendBinary(topicName, kind, payload) {
  // 보는 로봇이 있으면 그 로봇에게만 ("토픽\0이름" — 게이트웨이가 publish to). 대상이 이미 붙은 것 (Teleop 탭) 은 그대로
  if (state.focus && !topicName.includes('\0')) topicName = `${topicName}\0${state.focus}`;
  const bytes = body(topicName, kind, payload);
  if (!state.ws || state.ws.readyState !== WebSocket.OPEN) {
    // 새로고침 직후처럼 아직 연결 중이면 잠깐 모아뒀다가 열리면 보낸다 (첫 클릭 유실 방지)
    if (state.ws && state.ws.readyState === WebSocket.CONNECTING) {
      sendOutbox.push(bytes);
      if (sendOutbox.length > 100) sendOutbox.shift();
      return true;
    }
    toast(tr('Not connected yet. Try again in a moment.'));
    return false;
  }
  state.ws.send(bytes);
  return true;
}

function sendText(text) {
  if (state.ws && state.ws.readyState === WebSocket.OPEN) {
    state.ws.send(text);
    return true;
  }
  if (state.ws && state.ws.readyState === WebSocket.CONNECTING) {
    textOutbox.push(text);
    if (textOutbox.length > 100) textOutbox.shift();
    return true;
  }
  return false;
}

const RPC_MESSAGE = 6;  // rpc 의 답이 메시지 하나 (메시 전체 …) 인 프레임: 토픽 칸은 어느 토픽의 것인지 (받는 중 표시), 종류 뒤에 rpc 번호 (web_rpc.hpp)
function settleRpc(id, value, error) {
  const pending = rpcPending.get(id);
  if (!pending) return;
  rpcPending.delete(id);
  clearTimeout(pending.timer);
  if (value) pending.resolve(value);
  else pending.reject(new Error(error || 'rpc failed'));
}
function rpc(method, params = {}, timeoutMs = 10000, app = undefined) {
  const id = ++rpcSequence;
  return new Promise((resolve, reject) => {
    const timer = setTimeout(() => {
      rpcPending.delete(id);
      reject(new Error(`${method} timeout`));
    }, timeoutMs);
    rpcPending.set(id, { resolve, reject, timer });
    // app: 보는 로봇 — 게이트웨이가 처리기의 서비스 · 액션 · 발행을 그 로봇에게만 보낸다
    // app 을 주면 그 로봇에게 (예: 다른 로봇의 저장된 지도 읽기)
    const target = app ?? state.focus;
    if (!sendText(JSON.stringify({ id, method, params, lang: language, app: target || undefined }))) {
      clearTimeout(timer);
      rpcPending.delete(id);
      reject(new Error('websocket not connected'));
    }
  });
}

function onEvent(name, callback) {
  if (!eventHandlers.has(name)) eventHandlers.set(name, new Set());
  eventHandlers.get(name).add(callback);
  return () => eventHandlers.get(name)?.delete(callback);
}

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
  return sendBinary(topicName, 7, writer.data);
}
// lateral (linear.y) · vertical (linear.z) 은 드론 같은 로봇만 쓴다
// 주행 명령은 헤더에서 고른 대상 모두에게 (로봇이 없으면 — 로봇 한 대 직결 — 모두). to: 꼬리표 목록을 주면 그들에게 (전체 정지 · 빠진 대상 세우기)
function sendTwist(topicName, linear, angular, lateral = 0, vertical = 0, to = null) {
  const list = to || targetOrigins();
  if (!list.length && allApps().length) return false;  // App 이 붙었는데 대상이 아직 없다 (0.5 초 안): 모두에게 몰지 않는다
  const writer = new Writer();
  writer.f64(linear); writer.f64(lateral); writer.f64(vertical);
  writer.f64(0); writer.f64(0); writer.f64(angular);
  return sendBinary(list.length ? [topicName, ...list].join('\0') : topicName, 1, writer.data);
}
function sendString(topicName, text) {
  const writer = new Writer();
  writer.str(text);  // u16 길이: 65535 바이트까지 — 긴 것은 부르는 쪽이 나눠 보낸다
  return sendBinary(topicName, 2, writer.data);
}
// 게이트웨이 → 화면의 큰 메시지 (불러온 지도의 면 · 스플랫, 큰 점 구름): 조각으로 와서 여기서 합친다 — 작은 토픽이 그 사이에 온다 (형식: srf_viz/web/websocket.hpp)
const PART = 100;
let joining = null;  // 모으는 중인 것 { number, topic, origin, body, got }
let incoming = [];   // 로봇 → 게이트웨이에서 오는 중인 것 [{ topic, origin, part }]
const splitWire = (wire) => { const nul = wire.indexOf('\0'); return nul < 0 ? [wire, ''] : [wire.slice(0, nul), wire.slice(nul + 1)]; };
function joinPart(buffer) {  // 다 모이면 메시지를, 아니면 null
  const head = new DataView(buffer), number = head.getUint32(1, true), offset = head.getUint32(5, true), total = head.getUint32(9, true), bytes = new Uint8Array(buffer, 13);
  if (offset === 0) {
    const reader = new Reader(buffer.slice(13));
    reader.u8();
    const [topicName, origin] = splitWire(reader.str());
    joining = { number, topic: topicName, origin, body: new Uint8Array(total), got: 0 };
  }
  if (joining?.number !== number || joining.got !== offset) return null;  // 그만 듣기로 한 것의 남은 조각
  joining.body.set(bytes, offset);
  joining.got += bytes.length;
  updateTopicRow(joining.topic, 0);
  if (joining.got < total) return null;
  const whole = joining.body.buffer;
  joining = null;
  return whole;
}
// 그 토픽의 큰 메시지가 얼마나 왔나: '로봇에서 40 %' · '화면으로 40 %' ('' = 오는 중이 아니다)
function receivingText(topicName, origin = '') {
  const same = (item) => item.topic === topicName && (!origin || !item.origin || item.origin === origin), percent = (part) => `${Math.min(99, Math.floor(100 * part))} %`;
  if (joining && same(joining)) return tr('to the screen: %s', percent(joining.got / joining.body.length));
  const item = incoming.find(same);
  return item ? tr('from the robot: %s', percent(item.part)) : '';
}
// 고른 동안만 듣는 토픽 (onTopic 의 onDemand — 수십 MB 인 latched): 듣는 것의 목록을 알리면 게이트웨이가 마지막 것부터 준다
const onDemand = new Map();  // 토픽 → 듣는 부품 수
function tellListening(fresh = false) {  // fresh: 받아 둔 것을 비웠다 (로봇이 끊겼다 붙었다) — 처음부터 다시 받는다
  if (state.ws?.readyState === WebSocket.OPEN) state.ws.send(JSON.stringify({ type: 'listen', fresh, topics: [...onDemand.keys()] }));
}
function listenOnDemand(topicName, change) {
  const count = (onDemand.get(topicName) ?? 0) + change;
  if (count > 0) onDemand.set(topicName, count); else onDemand.delete(topicName);
  if (count === (change > 0 ? 1 : 0)) tellListening();
}
function forgetLatest(topicName, origin) {  // 듣지 않는 사이 바뀌었거나 보내다 그만두었다: 들고 있던 값 · 모으던 조각은 옛 것이다
  if (joining?.topic === topicName) joining = null;
  state.latestByOrigin.get(topicName)?.delete(origin);
  if (sharedLatest.get(topicName)) sharedLatest.delete(topicName);
  if (origin) robots.get(origin)?.latest.delete(topicName);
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
  if (options.onDemand) listenOnDemand(topicName, 1);
  return () => { if (state.subscribers.get(topicName)?.delete(callback) && options.onDemand) listenOnDemand(topicName, -1); };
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
let selfOrigin = '';  // 이 viz 자신의 App 꼬리표 "이름#id" (viz/self) — viz 가 낸 것 (출처 없는 메시지) 도 이 App 의 것으로 본다
// 로봇 (= 낸 App, 꼬리표 "이름#id"): 이름이 같아도 id 가 다르면 다른 로봇이다. 마지막 값 · tf · 표시 켜고 끄기 · 토픽 통계를 따로 든다
const robots = new Map();
// 로봇마다 끈 표시 (off.<이름>, '*' = 그 로봇을 안 그린다)
function saveRobotDisplays(robot) {
  urlState.setList('off.' + robot.name, [...(robot.visible ? [] : ['*']), ...Object.keys(robot.settings).filter((key) => robot.settings[key] === false)]);
}
function robotOf(origin) {
  let robot = robots.get(origin);
  if (!robot) {
    const off = urlState.list('off.' + originName(origin));
    robot = { origin, name: originName(origin), id: originId(origin), latest: new Map(), tf: new Map(), stats: new Map(),
      settings: Object.fromEntries(off.map((key) => [key, false])), visible: !off.includes('*'), at: 0 };
    robots.set(origin, robot);
    renderRobotPanels();
  }
  return robot;
}
// 이름만 받았으면 (예전 저장 · Qt 와 같은 이름 지정) 그 이름의 첫 로봇
function resolveRobot(key) {
  if (!key || robots.has(key)) return key;
  return [...robots.keys()].find((origin) => originName(origin) === key) || key;
}
// App 을 보이는 꼴 하나 (모든 목록 · 이름표 · 고르기): "이름#id" (id 앞 6 자리, 아는 App 과 겹치면 더 길게) — 이름은 App 의 네트워크 이름 (= 호스트 이름 = artifacts/<이름>), 바꾸지 않는다
function robotLabel(origin) {
  if (!origin) return '';
  const id = originId(origin);
  if (!id) return origin;
  let digits = 6;
  for (const other of robots.values()) while (other.id !== id && digits < 16 && other.id.startsWith(id.slice(0, digits))) digits += 1;
  return `${originName(origin)}#${id.slice(0, digits)}`;
}
// 그 로봇의 값 · tf 로 fn 을 부른다 (플러그인 표시는 host.latest · lookup 으로 읽으므로 그대로 그 로봇 것을 그린다)
function withRobot(robot, fn) {
  if (!robot) return fn();
  const saved = [state.latest, state.tf, drawingRobot];
  state.latest = robot.latest;
  state.tf = robot.tf;
  drawingRobot = robot;
  try { return fn(); } finally { [state.latest, state.tf, drawingRobot] = saved; }
}
// 2D · 3D 뷰마다 그릴 로봇 (화면 안 체크박스): 뷰 id → 꼬리표 Set. 없으면 (null) 모두. 로봇 뷰는 처음에 그 로봇만
const viewRobotSelection = new Map();
// 로봇 = odom 을 냈거나 로봇 몸 프레임 (…base_link · base_footprint) TF 를 낸 App (Qt · TUI 의 core::Robots 와 같은 규칙).
//   App 사이에 구분이 없다 (로봇 · viz · probe · tui 모두 같다): 대상 고르기 · App 표 · host.robots() 는 붙은 App 모두 (이름순)
function allApps() { return [...robots.values()].sort((a, b) => a.origin.localeCompare(b.origin)); }
// 여러 로봇 뷰에서 끈 로봇 (hide.<뷰 id> = 이름들) 은 새로고침 · 다시 연결 뒤에도 꺼 둔다. 새로 붙은 로봇은 켜진 채
const viewRobotsOff = (id) => new Set(urlState.list('hide.' + id));
const saveViewRobotsOff = (id, names) => urlState.setList('hide.' + id, names);
function viewSelection(id = activeView) {
  if (!viewRobotSelection.has(id)) {
    const stored = viewRobotsOff(id);  // 없음 = 모두 그린다 (무엇을 그릴지는 헤더의 대상이 정한다)
    viewRobotSelection.set(id, stored.size ? { has: (origin) => !stored.has(originName(origin)) } : null);
  }
  return viewRobotSelection.get(id);
}
// 그릴 App: 헤더에서 고른 대상 중 이 뷰에서 끄지 않은 것 (기준 ★ 은 늘 — 따라가기 · 정보 줄이 그 App). 데이터가 없는 App 은 그냥 비어 있다.
//   꼬리표 없는 데이터 (로봇 한 대 직결) 면 [null]
function drawnRobots() {
  if (!robots.size) return [null];
  const selection = viewSelection();
  const targets = new Set(targetOrigins());
  return [...robots.values()].filter((robot) => robot.visible && (!targets.size || targets.has(robot.origin)) &&
    (!selection || selection.has(robot.origin) || robot.origin === state.focus));
}
// 지도 출처 (2D · 3D 오른쪽 아래 지도 고르기 — host.setMapSource): undefined = 로봇마다 자기 지도 (겹쳐),
//   '로봇 꼬리표' = 그 로봇의 지도만 바닥에 (그 로봇을 체크 안 했어도), 'static' = 로봇 지도는 안 그린다 (플러그인이 받아 온 저장 지도를 once 표시로)
let mapSource;
// 이 표시를 그릴 로봇들: 지도 표시 (mapLayer) 는 지도 출처만, 나머지 (TF · 모델 · scan …) 는 체크한 로봇들
function overlayRobots(overlay, drawn) {
  if (!overlay.mapLayer || mapSource === undefined || !robots.size) return drawn;
  return mapSource !== 'static' && robots.has(mapSource) ? [robots.get(mapSource)] : [];
}
// 화면 안 (2D · 3D 왼쪽 아래) 로봇 체크박스: 체크 = 이 뷰에 그린다 (여럿이면 겹쳐), 이름 누르기 = 명령 대상 (보는 로봇)
let viewRobotsSignature = '';
let viewRobotExtra = null;  // host.setViewRobotExtra: 로봇 줄에 덧붙일 것 (origin) → { note, tone }
function renderViewRobots() {
  const box = document.getElementById('view-robots');
  if (!box) return;
  const mode = viewMode();
  const kind = viewRegistry.get(activeView)?.robots ?? (mode === 'map' || mode === '3d' ? 'scene' : 'target');
  box.hidden = targetOrigins().length < 1 || robots.size < 2 || kind !== 'scene';  // 2D · 3D 만 — 대상 · 기준은 헤더가 고른다
  const mapBox = document.getElementById('view-map');
  // 두 상자는 3D 에서 아래 줄 (controls3d) 위로: 줄이 길어지거나 좁은 화면에서 접혀도 가리지 않는다
  const above = mode === '3d' ? `${controls3d.offsetHeight + 16}px` : '';
  box.style.bottom = above;
  if (mapBox) {  // 오른쪽 아래 지도 고르기 (host.addSceneControl): 2D · 3D 에서만
    mapBox.hidden = kind !== 'scene' || !robots.size || !mapBox.childElementCount;
    mapBox.style.bottom = above;
  }
  if (box.hidden) return;
  const scene = kind === 'scene';
  const selection = viewSelection();
  const targets = new Set(targetOrigins());
  const list = allApps().filter((robot) => targets.has(robot.origin)).sort((a, b) => a.origin.localeCompare(b.origin));  // 대상만
  const extras = new Map(scene && viewRobotExtra ? list.map((robot) => [robot.origin, viewRobotExtra(robot.origin) || null]) : []);
  const signature = activeView + '#' + kind + '#' + state.focus + '#' + targetOrigins().join(',') + '#' + list.map((robot) => `${robot.origin}:${robotLabel(robot.origin)}:${!selection || selection.has(robot.origin)}:${performance.now() - robot.at < 5000}:${extras.get(robot.origin)?.note}:${extras.get(robot.origin)?.tone}:${displayList.map((item) => `${robot.settings[item.key] !== false}${baseSettings[item.key] ? 1 : 0}`).join('')}`).join('|');
  if (signature === viewRobotsSignature) return;
  viewRobotsSignature = signature;
  box.replaceChildren();
  const title = document.createElement('div');
  title.className = 'view-robots-title';
  title.textContent = tr('Apps: what to draw · ★ reference');
  box.append(title);
  const nameButton = (robot) => {
    const name = document.createElement('span');
    name.className = 'view-robot-name';
    name.textContent = (robot.origin === state.focus ? '★ ' : '') + robotLabel(robot.origin);
    name.title = robot.origin === state.focus ? tr('Reference ★: follow, info line, goals and initialpose (change it in the header)') : robot.origin;
    return name;
  };
  const dotOf = (robot) => {
    const dot = document.createElement('span');
    dot.className = `dot ${performance.now() - robot.at < 5000 ? 'on' : 'off'}`;
    return dot;
  };
  // 2D · 3D: 표 — 행 = 로봇, 열 = 그리기 · 표시 (TF · Scan · Points · 모델 · 경로). 칸은 그 로봇만 (왼쪽 Robots 의 로봇별 토글과 같은 값)
  const columns = viewRobotColumns();
  const table = document.createElement('table');
  table.className = 'view-robot-table';
  const head = table.createTHead().insertRow();
  for (const text of [tr('All'), tr('Robot'), ...columns.map((column) => column.label)]) {
    const th = document.createElement('th');
    th.textContent = text;
    head.append(th);
  }
  // 둘째 머리줄: 세로 전체 토글 — 그 열을 모든 App 에서 한 번에 (전체 열 = 모든 App 켜기 · 끄기)
  const allRow = table.tHead.insertRow();
  allRow.className = 'view-robot-all';
  const allCheck = (checked, title, onChange, disabled = false) => {
    const th = document.createElement('th');
    const box = document.createElement('input');
    box.type = 'checkbox';
    box.checked = checked;
    box.disabled = disabled;
    box.title = title;
    box.addEventListener('change', () => onChange(box.checked));
    th.append(box);
    allRow.append(th);
  };
  allCheck(list.every((robot) => !selection || selection.has(robot.origin)), tr('Show or hide all apps'), (on) => {
    saveViewRobotsOff(activeView, on ? new Set() : new Set(list.map((robot) => robot.name)));
    viewRobotSelection.delete(activeView);
    renderViewRobots();
  });
  { const th = document.createElement('th'); th.textContent = tr('All'); th.className = 'view-robot-all-label'; allRow.append(th); }
  for (const column of columns) {
    const globallyOff = column.keys.every((key) => !baseSettings[key]);
    allCheck(!globallyOff && list.every((robot) => column.keys.some((key) => robot.settings[key] !== false)), tr('Show or hide for all apps: %s', column.label), (on) => {
      if (on && globallyOff) for (const key of column.keys) applyViewSetting(key, true);
      for (const robot of list) {
        for (const key of column.keys) robot.settings[key] = on;
        saveRobotDisplays(robot);
      }
      robotPanelsBuilt = '';
      renderRobotPanels();
      renderViewRobots();
    });
  }
  const body = table.createTBody();
  for (const robot of list) {
    const row = body.insertRow();
    row.className = `view-robot${robot.origin === state.focus ? ' focus' : ''}`;
    const drawCell = row.insertCell();
    const check = document.createElement('input');
    check.type = 'checkbox';
    check.checked = !selection || selection.has(robot.origin);
    check.title = tr('Show or hide this robot (hidden: nothing of it is drawn here)');
    check.addEventListener('change', () => {
        const off = viewRobotsOff(activeView);
      if (check.checked) off.delete(robot.name); else off.add(robot.name);
      saveViewRobotsOff(activeView, off);
      viewRobotSelection.delete(activeView);
      renderViewRobots();
    });
    drawCell.append(check);
    const nameCell = row.insertCell();
    nameCell.className = 'view-robot-who';
    nameCell.append(dotOf(robot), nameButton(robot));
    const extra = extras.get(robot.origin);
    if (extra?.note) {  // 이 로봇이 지금 보는 지도 (srf-map)
      const note = document.createElement('div');
      note.className = `view-robot-note ${extra.tone || ''}`;
      note.textContent = extra.note;
      nameCell.append(note);
    }
    for (const column of columns) {
      const cell = row.insertCell();
      const box = document.createElement('input');
      box.type = 'checkbox';
      const globallyOff = column.keys.every((key) => !baseSettings[key]);
      box.checked = column.keys.some((key) => robot.settings[key] !== false) && !globallyOff;
      box.classList.toggle('globally-off', globallyOff);  // 위 도구 줄에서 꺼져 있다 — 체크하면 그것도 켠다
      box.title = globallyOff ? tr('Off in the tool bar above (%s). Checking it turns it on.', column.keys.join(', ')) : `${robotLabel(robot.origin)}: ${column.label} (${column.keys.join(', ')})`;
      box.addEventListener('change', () => {
        if (box.checked && globallyOff) for (const key of column.keys) applyViewSetting(key, true);
        for (const key of column.keys) robot.settings[key] = box.checked;
        saveRobotDisplays(robot);
        robotPanelsBuilt = '';  // 왼쪽 Robots 의 같은 토글도 다시
        renderRobotPanels();
        renderViewRobots();
      });
      cell.append(box);
    }
  }
  box.append(table);
}
// 로봇 표의 열: 있는 표시만 (플러그인이 더한 것). 한 칸이 여러 표시를 같이 켜고 끈다
function viewRobotColumns() {
  const have = new Set(displayList.map((item) => item.key));
  const columns = [
    { label: 'TF', keys: ['tf', 'axes'] },
    { label: tr('Scan'), keys: ['scan'] },
    { label: tr('Points'), keys: [...have].filter((key) => /points/.test(key) && !key.startsWith('map')) },
    { label: tr('Model'), keys: ['robot', 'urdf_visual'] },
    { label: tr('Plan'), keys: ['path'] },
    { label: tr('Local plan'), keys: ['local_plan'] },
    { label: tr('Trail'), keys: ['trail'] },
    { label: tr('Markers'), keys: ['map_markers', 'map_zones'] },  // srf-map markers 플러그인이 있을 때만
  ];
  return columns.map((column) => ({ ...column, keys: column.keys.filter((key) => have.has(key)) })).filter((column) => column.keys.length);
}
setInterval(renderViewRobots, 500);
function setFocusRobot(key = '') {
  const origin = resolveRobot(key);
  if (origin === state.focus) return;
  state.focus = origin;
  const robot = origin ? robotOf(origin) : null;
  if (robot) targetNames.add(robot.name);  // ★ 은 늘 대상 안
  state.latest = robot ? robot.latest : sharedLatest;
  state.tf = robot ? robot.tf : sharedTf;
  state.robotConnected = !robot || robot.latest.size > 0;
  renderRobotPanels();
  renderViewRobots();
  updateRobotStatus();
  window.dispatchEvent(new CustomEvent('robot-focus', { detail: origin }));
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
function forgetRestartedRobots() {
  const now = performance.now();
  for (const [origin, robot] of robots) {
    if (now - robot.at < 5000) continue;
    const fresh = [...robots.values()].find((other) => other !== robot && other.name === robot.name && now - other.at < 5000);
    if (!fresh) continue;
    robots.delete(origin);
    for (const byOrigin of state.latestByOrigin.values()) byOrigin.delete(origin);
    if (state.focus === origin) {
      choosingTargets = true;  // 사람이 고른 것이 아니다
      try { setFocusRobot(fresh.origin); } finally { choosingTargets = false; }
    }
    robotPanelsBuilt = '';
  }
}
setInterval(forgetRestartedRobots, 1000);

// ---- 대상 (명령을 같이 받는 로봇들) · 기준 ★ (= state.focus: 화면 · 따라가기 · 한 로봇에게만 가는 명령) — core::Robots 와 같은 규칙 ----
//   로봇이 있으면 대상은 1 대 이상, 기준은 대상 안. 대상 모두에게: 텔레옵 · 정지 · 내비 취소 · SLAM 시작/정지 · 지도 load/unload · 충돌 토글
//   (host.sendTwist · host.rpcTargets). 기준에게만: 목표 · initialpose · 경유점 · 경로 미리보기 · 지도 저장/복사 · 장치 패널 (host.rpc · sendBinary).
//   사람이 고른 것만 이름으로 주소에 적는다 (targets=기준&targets=나머지…). 저절로 고른 것은 적지 않는다
const targetNames = new Set();
const savedTargets = urlState.list('targets');
let choosingTargets = false;  // 저절로 고르는 중 (ensureTargets)
const savedApplied = new Set();  // 저장한 고름을 이미 적용한 이름 (붙을 때 한 번)
const liveRobot = (robot) => performance.now() - robot.at < 5000;
// 이름의 지금 꼬리표 (다시 켠 로봇은 살아 있는 새 것)
function originOfName(name) { const list = allApps().filter((robot) => robot.name === name); return (list.find(liveRobot) || list[0])?.origin || ''; }
function targetOrigins() { return [...new Set([...targetNames].map(originOfName).filter(Boolean))].sort(); }
function targetsText() {
  const count = targetOrigins().length;
  return state.focus ? `★ ${robotLabel(state.focus)}${count > 1 ? ` +${count - 1}` : ''}` : '';
}
let targetsSignature = '';
function targetsChanged() {
  if (!allApps().length) return;
  const signature = targetOrigins().join(',') + '#' + state.focus;
  if (signature === targetsSignature) return;
  targetsSignature = signature;
  const reference = originName(state.focus);
  if (!choosingTargets) urlState.setList('targets', [reference, ...[...targetNames].filter((name) => name !== reference)].filter(Boolean));
  renderTargetButton();
  renderTargetMenu();
  viewRobotsSignature = '';
  renderViewRobots();
  window.dispatchEvent(new CustomEvent('robot-targets'));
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
  for (const robot of list) {
    if (savedApplied.has(robot.name)) continue;
    savedApplied.add(robot.name);
    if (savedTargets.includes(robot.name)) targetNames.add(robot.name);
    if (savedTargets[0] === robot.name) reference = robot.origin;
  }
  // 대상이 없거나 저절로 고를 것이 아닌 App 뿐이면: 고를 만한 App 중 첫째 (없으면 아무 App — core::Robots 와 같다).
  //   고를 것이 아닌 것 = 받는 것 (구독 · 서비스) 이 없는 App (중계만 하는 router), 이 viz 자신 (사람이 골라 주소에 적힌 것이면 둔다):
  //   viz 의 소식이 로봇보다 먼저 온 날은 viz 가 ★ 로 남아 화면이 비었다
  const picked = urlState.list('targets');
  const passOver = (robot) => !robot || robot.silent || (robot.origin === selfOrigin && !picked.includes(robot.name));
  if (targetOrigins().every((origin) => passOver(robots.get(origin)))) {
    const next = list.find((robot) => !passOver(robot));
    if (next) targetNames.clear();
    if (next || !targetOrigins().length) targetNames.add((next || robots.get(state.focus) || list[0]).name);
  }
  const current = robots.get(state.focus);
  if (reference) setFocusRobot(reference);
  else if (!current || !targetNames.has(current.name)) setFocusRobot(targetOrigins()[0]);
  else if (originOfName(current.name) !== state.focus) setFocusRobot(originOfName(current.name));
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
    if (targetOrigins().length <= 1) { toast(tr('At least one target is needed. Choose another robot first.')); return; }
    targetNames.delete(name);
    sendTwist('cmd_vel_teleop', 0, 0, 0, 0, [origin]);  // 빠지는 로봇은 세운다
    if (originName(state.focus) === name) setFocusRobot(targetOrigins()[0]);
  }
  targetsChanged();
}
// 그 로봇만 대상 + 기준 ★ (층에서 줄 몸체를 누를 때)
function selectOnlyTarget(origin) {
  setFocusRobot(origin);
  const dropped = targetOrigins().filter((other) => other !== origin);
  targetNames.clear();
  targetNames.add(originName(origin));
  if (dropped.length) sendTwist('cmd_vel_teleop', 0, 0, 0, 0, dropped);  // 빠지는 로봇은 세운다
  targetsChanged();
}
function selectAllTargets() { for (const robot of allApps()) if (!robot.silent) targetNames.add(robot.name); targetsChanged(); }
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
  if (!list.length && allApps().length) return Promise.resolve([{ origin: '', error: new Error(tr('No target yet. Try again in a moment.')) }]);
  const one = (origin) => rpc(method, params, timeoutMs, origin || undefined).then((value) => ({ origin, value }), (error) => ({ origin, error }));
  return Promise.all(list.length ? list.map(one) : [one('')]);
}
// 기준에게만 가는 명령을 보낼 때: 대상이 여럿이면 알린다
function noteReferenceOnly(what) {
  if (targetOrigins().length > 1) toast(tr('%s → only %s (reference ★)', what, robotLabel(state.focus)), 4000, true);
}

// 헤더 오른쪽 대상 고르기: 단추 "대상 ★ robot1#9b9993 +1 ▾" → 떠 있는 층 (붙은 App 모두 — 구분 없이 이름순: ☑ 대상 · ★ 기준 · ● 연결 · 이름#id · rtt · 마지막 수신)
let robotLinks = new Map();  // host.setRobotLinks (Apps 플러그인): 꼬리표 → { rtt_ms }
function renderTargetButton() {
  const picker = $('target-picker');
  if (!picker) return;
  const has = allApps().length > 0;
  picker.hidden = !has;
  $('robot-status').hidden = has;  // App 이 붙어 있으면 연결 상태는 층의 점이 보인다
  if (has) $('target-text').textContent = targetsText();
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
  menu.setAttribute('aria-label', tr('Target robots'));
  menu.tabIndex = -1;
  const head = document.createElement('div');
  head.className = 'target-menu-head';
  head.textContent = tr('☑ target: receives the commands · ★ reference: view, goals, initialpose');
  const list = document.createElement('div');
  list.className = 'target-menu-list';
  const foot = document.createElement('div');
  foot.className = 'target-menu-foot';
  const all = document.createElement('button');
  all.type = 'button';
  all.textContent = tr('Select all');
  all.addEventListener('click', selectAllTargets);
  const none = document.createElement('button');
  none.type = 'button';
  none.textContent = tr('Select none');
  none.title = tr('Keeps only the reference ★');
  none.addEventListener('click', selectNoTargets);
  const keys = document.createElement('span');
  keys.className = 'muted';
  keys.textContent = tr('↑↓ · Space target · * / Enter reference · Esc');
  foot.append(all, none, keys);
  menu.append(head, list, foot);
  const rect = button.getBoundingClientRect();
  menu.style.right = `${Math.max(4, window.innerWidth - rect.right)}px`;  // 헤더 오른쪽 끝: 단추 오른쪽에 맞춰 아래로 (화면 밖으로 안 나가게)
  menu.style.top = `${rect.bottom + 4}px`;
  document.body.append(menu);
  button.setAttribute('aria-expanded', 'true');
  let active = Math.max(0, allApps().findIndex((robot) => robot.origin === state.focus));
  const rows = () => [...list.querySelectorAll('.target-row')];
  const focusRow = (index) => {
    const all = rows();
    if (!all.length) return;
    active = (index + all.length) % all.length;
    all[active].focus();
  };
  menu.addEventListener('keydown', (event) => {
    event.stopPropagation();  // 층이 열린 동안 WASD · F 같은 지도 키가 먹지 않게
    const row = rows()[active];
    const origin = row?.dataset.origin;
    if (event.key === 'Escape') { event.preventDefault(); closeTargetMenu(); button.focus(); }
    else if (event.key === 'ArrowDown') { event.preventDefault(); focusRow(active + 1); }
    else if (event.key === 'ArrowUp') { event.preventDefault(); focusRow(active - 1); }
    else if (event.key === ' ' && origin) { event.preventDefault(); setTargeted(origin, !targetNames.has(originName(origin))); }
    else if ((event.key === '*' || event.key === 'Enter') && origin) { event.preventDefault(); setFocusRobot(origin); }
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
  const robotsNow = allApps();
  const signature = robotsNow.map((robot) => robot.origin).join('|');
  if (list.dataset.signature !== signature) {
    list.dataset.signature = signature;
    list.replaceChildren(...robotsNow.map((robot) => {
      const row = document.createElement('div');
      row.className = 'target-row';
      row.dataset.origin = robot.origin;
      row.tabIndex = 0;
      row.setAttribute('role', 'option');
      const check = document.createElement('input');
      check.type = 'checkbox';
      check.tabIndex = -1;
      check.title = tr('Target: receives the commands (Space)');
      check.addEventListener('change', () => setTargeted(robot.origin, check.checked));
      const star = document.createElement('button');
      star.type = 'button';
      star.className = 'target-star';
      star.tabIndex = -1;
      star.title = tr('Reference ★: view, follow, goals, initialpose (* or Enter)');
      star.addEventListener('click', () => setFocusRobot(robot.origin));
      const dot = document.createElement('span');
      const name = document.createElement('span');
      name.className = 'target-name';
      const rtt = document.createElement('span');
      rtt.className = 'target-rtt muted';
      const age = document.createElement('span');
      age.className = 'target-age muted';
      row.append(check, star, dot, name, rtt, age);
      row.addEventListener('click', (event) => { if (event.target !== check && event.target !== star) selectOnlyTarget(robot.origin); });  // 몸체 = 그놈만 대상 + ★
      return row;
    }));
  }
  const now = performance.now();
  for (const row of list.querySelectorAll('.target-row')) {
    const robot = robots.get(row.dataset.origin);
    if (!robot) continue;
    const [check, star, dot, name, rtt, age] = row.children;
    const targeted = targetNames.has(robot.name) && originOfName(robot.name) === robot.origin;
    const reference = robot.origin === state.focus;
    check.checked = targeted;
    row.setAttribute('aria-selected', String(targeted));
    row.classList.toggle('reference', reference);
    star.textContent = reference ? '★' : '☆';
    star.setAttribute('aria-pressed', String(reference));
    const live = liveRobot(robot);
    dot.className = `target-dot ${live ? 'on' : 'off'}`;
    dot.title = live ? tr('Connected') : tr('Lost (nothing heard for over 5 s)');
    dot.textContent = live ? '●' : '○';
    name.textContent = robotLabel(robot.origin);
    const link = robotLinks.get(robot.origin);
    rtt.textContent = live && Number.isFinite(link?.rtt_ms) ? `${link.rtt_ms.toFixed(0)} ms` : '';
    const seconds = robot.at ? (now - robot.at) / 1000 : Infinity;
    age.textContent = !Number.isFinite(seconds) ? tr('not heard') : seconds < 1 ? tr('just now') : tr('%s s ago', seconds.toFixed(seconds < 10 ? 1 : 0));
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
    line.textContent = all
      ? `→ ${targetsText()}${count > 1 ? ' ' + tr('(all targets)') : ''}${note ? ` · ${note}` : ''}`
      : `→ ★ ${robotLabel(state.focus)}${count > 1 ? ' ' + tr('(reference only)') : ''}`;
    line.title = targetOrigins().map(robotLabel).join(', ');
  };
  window.addEventListener('robot-targets', refresh);
  window.addEventListener('robot-focus', refresh);
  setInterval(refresh, 1000);
  refresh();
}

// ---- 왼쪽 Robots: 로봇마다 보이기 · 표시 켜고 끄기 · 그 로봇이 내는 토픽 (Hz) ----
const displayList = [];  // addDisplay 가 모은다: { key, label, color, topics }
const displayTopics = new Map();  // 토픽 → 그 토픽을 그리는 표시 키들 (overlay.topics) — App 아래 토픽 줄의 "표시" 토글이 켜고 끈다
let robotPanelsBuilt = '';
function renderRobotPanels() {
  const holder = document.getElementById('robot-panels');
  if (!holder) return;
  holder.closest('section').hidden = robots.size === 0;
  const signature = [...robots.keys()].join('|') + '#' + displayList.length + '#' + state.focus;
  if (signature !== robotPanelsBuilt) {
    robotPanelsBuilt = signature;
    const open = new Set([...holder.querySelectorAll('details[open]')].map((item) => item.dataset.robot));
    holder.replaceChildren();
    for (const robot of [...robots.values()].sort((a, b) => a.origin.localeCompare(b.origin))) {
      const details = document.createElement('details');
      details.className = 'robot-panel';
      details.dataset.robot = robot.origin;
      details.open = open.has(robot.origin);
      const summary = document.createElement('summary');
      const visible = document.createElement('input');
      visible.type = 'checkbox';
      visible.checked = robot.visible;
      visible.title = tr('Draw this robot in 2D and 3D (views that show all robots)');
      visible.addEventListener('click', (event) => event.stopPropagation());
      visible.addEventListener('change', () => { robot.visible = visible.checked; saveRobotDisplays(robot); });
      const dot = document.createElement('span');
      dot.className = 'dot';
      const name = document.createElement('span');
      name.className = 'robot-name';
      name.title = robot.origin;
      summary.append(visible, dot, name);
      const displaysBox = document.createElement('div');
      displaysBox.className = 'displays robot-displays';
      for (const { key, label, topics } of displayList) {
        if (key === 'grid' || topics?.length) continue;  // 격자는 한 번 그린다 · 토픽이 있는 표시는 아래 토픽 줄의 "표시" 토글
        const row = document.createElement('label');
        const box = document.createElement('input');
        box.type = 'checkbox';
        box.checked = robot.settings[key] !== false;
        box.addEventListener('change', () => { robot.settings[key] = box.checked; saveRobotDisplays(robot); });
        row.append(box, document.createTextNode(label));
        displaysBox.append(row);
      }
      const topicsBox = document.createElement('div');
      topicsBox.className = 'robot-topics';
      details.append(summary, displaysBox, topicsBox);
      holder.append(details);
    }
  }
  const now = performance.now();
  // 내는 App 이 없는 토픽 (viz 플러그인이 받으려고 걸어 둔 것): 주인은 그것을 구독한 viz 자신 — viz App 아래에 "받기만" 으로 둔다
  const published = new Set();
  for (const robot of robots.values()) {
    for (const name of robot.stats.keys()) published.add(name);
    for (const name of robot.publishes || []) published.add(name);
  }
  const waiting = [...topicCatalog.keys()].filter((name) => !published.has(name));
  for (const details of holder.children) {
    const robot = robots.get(details.dataset.robot);
    if (!robot) continue;
    details.querySelector('.dot').className = `dot ${now - robot.at < 5000 ? 'on' : 'off'}`;
    details.querySelector('.robot-name').textContent = robotLabel(robot.origin);
    if (!details.open) continue;
    // 이 App 에서 받은 토픽: 구독 체크 (게이트웨이가 토픽 이름 단위로 켜고 끈다 — 모든 App 의 같은 이름이 같이) · 이 App 에서의 Hz · 종류. 누르면 자세히
    // 이 App 이 내는 토픽 (srf/apps 의 publishes — 아직 메시지가 안 온 것도) + 실제로 받은 토픽. viz 가 받을 줄 모르는 (등록 안 된) 토픽은 흐리게 · 토글 없이
    const mine = robot.origin === selfOrigin ? waiting : [];  // viz 자신: 구독만 하고 아무도 안 내는 토픽도 그 주인으로
    const names = [...new Set([...(robot.publishes || []), ...robot.stats.keys(), ...mine])].sort((a, b) => a.localeCompare(b));
    const rows = names.map((topicName) => {
      const onlySubscribed = mine.includes(topicName) && !robot.stats.has(topicName) && !(robot.publishes || new Set()).has(topicName);
      const stats = robot.stats.get(topicName) || {};
      const known = topicCatalog.has(topicName);
      const info = topicCatalog.get(topicName) || { name: topicName, subscribed: false };
      const subscribed = known && info.subscribed !== false && !(info.muted || []).includes(robot.name);  // App 단위 구독
      const row = document.createElement('div');
      row.className = `topic robot-topic${subscribed ? '' : ' off'}`;
      if (!known) row.title = tr('%s: not registered in viz, so it cannot be received. It can be switched on once a plugin registers it.', topicName);
      if (onlySubscribed) row.title = tr('%s: subscribed to by %s, but no connected app publishes it (a robot without that node)', topicName, robotLabel(robot.origin));
      const main = document.createElement('div');
      main.className = 'topic-main';
      const checkbox = document.createElement('input');
      checkbox.type = 'checkbox';
      checkbox.checked = subscribed;
      checkbox.disabled = !known;
      checkbox.title = tr('Subscribe: receive this topic from %s (only from this app)', robotLabel(robot.origin));
      checkbox.addEventListener('click', (event) => event.stopPropagation());
      checkbox.addEventListener('change', () => {
        const on = checkbox.checked;
        rpc(on ? 'topic/subscribe' : 'topic/unsubscribe', onlySubscribed ? { name: topicName } : { name: topicName, app: robot.name }).then((reply) => {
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
      meta.textContent = (info.kind !== undefined ? topicMetaText(info) : '') + (onlySubscribed ? ' · ' + tr('nobody publishes it') : '');
      main.append(checkbox, nameNode, hz, meta);
      main.addEventListener('click', () => openTopicModal(info));
      row.append(main);
      return row;
    });
    const legend = document.createElement('div');  // 머리줄: 토픽 줄과 같은 칸
    legend.className = 'robot-topic-legend';
    for (const [text, title] of [[tr('Sub'), tr('Receive this topic from this app (not received: not drawn)')], [tr('Topic'), tr('Topics this app publishes')], ['Hz', tr('Rate received from this app')]]) {
      const cell = document.createElement('span');
      cell.textContent = text;
      cell.title = title;
      legend.append(cell);
    }
    details.querySelector('.robot-topics').replaceChildren(legend, ...rows);
  }
  // 공용 Topics: viz 플러그인이 받으려고 걸어 둔 토픽 중 어느 App 도 내지 않는 것만 (내는 App 이 있으면 — 아직 한 번도 안 왔어도 — 그 App 아래에 있다).
  //   예: DepthProcessorNode 가 없는 로봇의 camera/depth/image_rect_raw/process, 2D 라이다 로봇의 costmap_voxels. 없으면 섹션을 숨긴다
  const seen = new Set();
  for (const robot of robots.values()) {
    for (const name of robot.stats.keys()) seen.add(name);
    for (const name of robot.publishes || []) seen.add(name);  // App 정보 (srf/apps/<id>) 가 알려 준 내는 토픽
  }
  if (selfOrigin && robots.has(selfOrigin)) for (const name of waiting) seen.add(name);  // 내는 App 없는 토픽은 viz App 아래 (받기만)
  let left = 0;
  for (const row of document.querySelectorAll('#topics > .topic')) {
    const hidden = robots.size > 0 && seen.has(row.dataset.topic);
    row.hidden = hidden;
    if (!hidden) left += 1;
  }
  const topicsSection = document.getElementById('topics-section');
  if (topicsSection) {
    topicsSection.style.display = robots.size > 0 && left === 0 ? 'none' : '';  // (섹션 CSS 가 display 를 정해 hidden 속성이 안 먹는다)
    topicsSection.querySelector('h2').textContent = robots.size > 0 ? tr('Topics (nobody publishes them)') : tr('Topics');
    topicsSection.title = robots.size > 0 ? tr('Topics the viz plugins wait for, but no connected app publishes them (a robot without that node)') : '';
  }
}
setInterval(renderRobotPanels, 1000);
// App 마다 내는 토픽 (전체 소개 — app/info → 그 App 의 srf/apps/<id>): 5 초마다. App 아래 토픽 목록이 이것으로 (아직 메시지가 안 온 토픽도)
setInterval(() => {
  for (const robot of robots.values()) {
    if (performance.now() - robot.at > 5000) continue;  // 끊긴 App 은 건너뛴다
    rpc('app/info', { app: robot.origin }, 3000).then((info) => {
      if (Array.isArray(info?.publishes)) robot.publishes = new Set(info.publishes);
      if (typeof info?.receives === 'number') robot.silent = info.receives === 0;
    }).catch(() => {});
  }
}, 5000);

function toast(message, ms = 4000, ok = false) {  // ok: 됐다는 말 · 알림 (초록), 아니면 안 됐다는 말 (빨강)
  const element = $('toast');
  element.classList.toggle('ok', ok);
  element.textContent = message;
  element.classList.add('show');
  clearTimeout(toast.timer);
  toast.timer = setTimeout(() => element.classList.remove('show'), ms);
}

let currentPluginView = null;
const viewRegistry = new Map();
let activeView = null;
// 지금 뷰가 닫히거나 지워졌다: 열린 첫 뷰로 (없으면 빈 가운데)
function activateNextView() {
  activeView = null;
  const next = [...viewRegistry.values()].find((view) => !view.closed);
  if (next) activateView(next.id);
  else showViewTools(null);
}
function setViewClosed(view, closed) {
  if (view.closed === closed) return;
  view.closed = closed;
  view.tab.hidden = closed;
  urlState.setFlag('views', view.key, !closed, view.standardOpen);
  if (closed) {
    view.panel.classList.remove('active');
    const sceneMode = sceneViews.get(view.id);
    if (sceneMode && sceneHolders[sceneMode] === view.panel) moveScene(sceneMode, sceneHomes[sceneMode]);  // 화면을 원래 자리로
    if (activeView === view.id) activateNextView();
  }
  scheduleUrlState();
}
// 탭 줄 끝 "+ ▾": 닫힌 뷰 (× 로 닫은 것 · 처음엔 닫힌 로봇별 뷰) 를 골라 다시 연다
function toggleViewMenu() {
  const button = $('view-add');
  const existing = document.querySelector('.view-add-menu');
  if (existing) { existing.dispatchEvent(new Event('close')); return; }
  const menu = document.createElement('div');
  menu.className = 'view-add-menu';
  menu.setAttribute('role', 'menu');
  const closed = [...viewRegistry.values()].filter((view) => view.closed);
  for (const view of closed) {
    const item = document.createElement('button');
    item.type = 'button';
    item.setAttribute('role', 'menuitem');
    item.textContent = view.title;
    item.addEventListener('click', () => { done(); view.open(); });
    menu.append(item);
  }
  if (!closed.length) {
    const empty = document.createElement('div');
    empty.className = 'muted';
    empty.textContent = tr('All views are open');
    menu.append(empty);
  }
  const rect = button.getBoundingClientRect();
  menu.style.left = `${Math.max(4, Math.min(rect.left, window.innerWidth - 220))}px`;
  menu.style.top = `${rect.bottom + 2}px`;
  document.body.append(menu);
  button.setAttribute('aria-expanded', 'true');
  menu.querySelector('button')?.focus();
  const outside = (event) => { if (!menu.contains(event.target) && event.target !== button) done(); };
  const escape = (event) => { if (event.key === 'Escape') done(); };
  function done() {
    menu.remove();
    button.setAttribute('aria-expanded', 'false');
    document.removeEventListener('pointerdown', outside, true);
    document.removeEventListener('keydown', escape, true);
  }
  menu.addEventListener('close', done);
  document.addEventListener('pointerdown', outside, true);
  document.addEventListener('keydown', escape, true);
}
$('view-add').addEventListener('click', toggleViewMenu);
const sceneViews = new Map();  // 장면 뷰 id → 'map' | '3d' (host.addSceneView — 코어 2D/3D 화면을 그 탭에서 그린다)
const viewMode = (id = activeView) => sceneViews.get(id) ?? id;  // 'map' · '3d' · 그 밖의 뷰 id

const pluginHints = [];  // host.addHint — 2D · 3D 화면의 안내 줄 끝에 플러그인이 붙인 글
function renderHint() {
  const mode = viewMode();
  $('hint').textContent = mode === '3d'
    ? [tr('left drag orbit · right/shift drag pan · wheel zoom'), ...pluginHints].join(' · ')
    : mode === 'map'
      ? [tr('drag pan · wheel zoom · click 2D goal'), ...pluginHints].join(' · ')
      : '';  // 플러그인의 탭은 자기 자리에 설명을 둔다 (화면 위에 떠서 겹치지 않게)
}

function activateView(id) {
  const selected = viewRegistry.get(id);
  if (!selected || selected.closed) {
    return;
  }
  activeView = id;
  for (const item of viewRegistry.values()) {
    item.tab.classList.toggle('active', item.id === id);
    item.panel.classList.toggle('active', item.id === id);
  }
  const sceneMode = sceneViews.get(id);
  if (sceneMode) moveScene(sceneMode, selected.panel);  // 코어 2D/3D 화면 (canvas · 위에 얹힌 것들) 을 이 탭으로 옮긴다
  renderHint();
  showViewTools(selected.tools === true ? 'scene' : Array.isArray(selected.tools) ? id : null);
  syncViewTools();
  renderViewRobots();
  scheduleUrlState();
  if (typeof resizeCanvas === 'function') {
    resizeCanvas();
  }
}

const viewToolDefs = [
  [tr('Grid'), 'grid'],
];  // 나머지 (Visual · Collision · Axes · Scan …) 는 플러그인이 addOverlay 의 tool 로 더한다

function syncViewTools() {
  for (const button of document.querySelectorAll('.view-tool')) {
    button.classList.toggle('active', Boolean(state.settings[button.dataset.setting]));
  }
}

function applyViewSetting(key, value) {
  state.settings[key] = value;
  scheduleUrlState();
  const checkbox = document.querySelector(`#displays input[data-key="${key}"]`);
  if (checkbox) {
    checkbox.checked = value;
  }
  syncViewTools();
}

// 도구 줄 (탭 줄 바로 아래) 은 지금 뷰의 버튼 묶음만 보인다: 'scene' = 코어 2D · 3D 화면 토글 (Grid + addOverlay 의 tool) —
//   addView({ tools: true }) 인 뷰 (2D · 3D · 로봇 뷰 · MoveIt), addView({ tools: [{ label, key }] }) 는 그 뷰만의 묶음 (열쇠 = 뷰 id)
function viewToolGroup(name) {
  const bar = $('view-tools');
  let group = [...bar.children].find((item) => item.dataset.group === name);
  if (!group) {
    group = document.createElement('div');
    group.className = 'view-tool-group';
    group.dataset.group = name;
    group.hidden = true;
    bar.append(group);
  }
  return group;
}

function showViewTools(name) {
  const bar = $('view-tools');
  let shown = false;
  for (const group of bar.children) {
    group.hidden = group.dataset.group !== name || group.childElementCount === 0;
    shown ||= !group.hidden;
  }
  bar.classList.toggle('has-tools', shown);  // 버튼이 없는 뷰 (Robots · Apps …) 는 줄째 숨긴다
}

function addViewToolButton(label, key, groupName = 'scene') {
  const bar = viewToolGroup(groupName);
  if (bar.querySelector(`[data-setting="${key}"]`)) return;
  const button = document.createElement('button');
  button.type = 'button';
  button.className = 'view-tool';
  button.dataset.setting = key;
  button.textContent = label;
  button.addEventListener('click', () => applyViewSetting(key, !state.settings[key]));
  bar.append(button);
  syncViewTools();
}

function buildViewTools() {
  for (const [label, key] of viewToolDefs) addViewToolButton(label, key);
}

function topicMetaText(info) {
  return `${info.stats_short ? `${info.stats_short} · ` : ''}${KIND_NAMES[info.kind] ?? info.kind} · ${info.source || 'core'}`;
}

function openTopicModal(info) {
  openTopicName = info.name;
  openTopicDetail = null;
  topicEchoPaused = false;
  askTopicDetail();
  const modal = $('topic-modal');
  if (!modal) return;
  modal.hidden = false;
  renderTopicModal(info);
}

// 발행자 · 구독자 (App · 노드 · 클래스 · 진짜 QoS · 그 App 이 센 받음 · 버림): 창을 연 때와 열려 있는 동안 5 초마다 묻는다
let openTopicDetail = null;
let askingTopicDetail = false;
async function askTopicDetail() {
  const name = openTopicName;
  if (!name || askingTopicDetail) return;
  askingTopicDetail = true;
  try {
    const detail = await rpc('topic/detail', { name }, 30000);  // 답하지 않는 App 이 있으면 그 시간 제한만큼 걸린다
    if (openTopicName === name) openTopicDetail = detail;
  } catch { /* 다음 차례에 다시 묻는다 */ } finally {
    askingTopicDetail = false;
  }
  if (openTopicName && openTopicName !== name) askTopicDetail();  // 묻는 사이 다른 토픽을 열었다
  else showTopicDetail();
}
setInterval(askTopicDetail, 5000);

function showTopicDetail() {
  const holder = $('topic-modal-endpoints');
  if (!holder) return;
  const line = (className, text) => {
    const node = document.createElement('div');
    node.className = className;
    node.textContent = text;
    return node;
  };
  if (!openTopicDetail) {
    holder.replaceChildren(line('endpoint-note', tr('Asking for publishers and subscribers…')));
    return;
  }
  const rows = [line('endpoint-note', `type ${openTopicDetail.type || '?'}`)];
  for (const [title, list] of [[tr('Publishers'), openTopicDetail.publishers], [tr('Subscribers'), openTopicDetail.subscriptions]]) {
    rows.push(line('endpoint-title', `${title} (${list.length}) ${tr('app · node · class')}`));
    for (const endpoint of list) {
      const who = line('endpoint-who', '');
      who.append(line('', endpoint.app), line('', endpoint.node), line('', endpoint.node_class));
      rows.push(who, line('endpoint-note', endpoint.qos));
      if (endpoint.stats) rows.push(line(endpoint.attention ? 'endpoint-note attention' : 'endpoint-note', endpoint.stats));
    }
  }
  for (const app of openTopicDetail.unknown) rows.push(line('endpoint-note attention', tr('? no answer from %s: its publishers and subscribers are unknown', app)));
  holder.replaceChildren(...rows);
}

function closeTopicModal() {
  openTopicName = '';
  const modal = $('topic-modal');
  if (modal) modal.hidden = true;
}

function renderTopicModal(info) {
  const modal = $('topic-modal');
  if (!modal || modal.hidden) return;
  const title = $('topic-modal-title');
  const body = $('topic-modal-body');
  if (!title || !body) return;
  title.textContent = info.name;
  body.replaceChildren();
  const full = document.createElement('div');
  full.className = 'topic-modal-name';
  full.textContent = info.name;
  body.append(full);
  const stats = state.stats.get(info.name);
  const known = topicCatalog.has(info.name);  // viz 에 등록되지 않은 토픽은 받을 수 없다: 발행자 · 구독자만 보인다
  const values = !known ? [['viz', tr('not registered, not received')]] : [
    [tr('kind'), `${KIND_NAMES[info.kind] ?? info.kind} (${info.kind})`],
    [tr('source'), info.source || 'core'],
    ['viz qos', info.qos || 'default'],
    [tr('subscribed'), info.subscribed ? tr('on') : tr('off')],
    [tr('rate'), stats && stats.hz ? `${stats.hz.toFixed(1)} Hz` : '-'],
    [tr('received'), stats ? String(stats.count) : '0'],
    [tr('queue'), info.stats || '-'],
  ];
  for (const [key, value] of values) {
    const row = document.createElement('div');
    row.className = 'topic-modal-row';
    const left = document.createElement('span');
    left.textContent = key;
    const right = document.createElement('span');
    right.textContent = value;
    row.append(left, right);
    body.append(row);
  }
  const toggle = document.createElement('label');
  toggle.className = 'topic-modal-toggle';
  const checkbox = document.createElement('input');
  checkbox.type = 'checkbox';
  checkbox.checked = Boolean(info.subscribed);
  checkbox.addEventListener('change', async () => {
    checkbox.disabled = true;
    try {
      await setTopicSubscribed(info.name, checkbox.checked);
    } catch (error) {
      checkbox.checked = !checkbox.checked;
      toast(`topic ${info.name}: ${error.message}`);
    } finally {
      checkbox.disabled = false;
      const latest = topicCatalog.get(info.name);
      if (latest) renderTopicModal(latest);
    }
  });
  toggle.append(checkbox, document.createTextNode(` ${tr('subscribed')}`));
  if (known) body.append(toggle);

  const endpoints = document.createElement('div');
  endpoints.id = 'topic-modal-endpoints';
  endpoints.className = 'topic-modal-endpoints';
  body.append(endpoints);
  showTopicDetail();
  if (!known) return;

  // 마지막 메시지 (ros2 topic echo 처럼): 0.5초마다 고친다. 큰 바이트 배열은 크기만, 긴 배열은 앞부분만
  const echoHead = document.createElement('label');
  echoHead.className = 'topic-modal-toggle';
  const pause = document.createElement('input');
  pause.type = 'checkbox';
  pause.checked = topicEchoPaused;
  pause.addEventListener('change', () => { topicEchoPaused = pause.checked; });
  const copy = document.createElement('button');
  copy.type = 'button';
  copy.className = 'topic-modal-copy';
  copy.textContent = tr('Copy');
  copy.title = tr('Copy the whole last message, also the part cut off here');
  copy.addEventListener('click', async (event) => {
    event.preventDefault();  // label 안이라 멈춤 체크박스가 같이 눌리지 않게
    const ok = await copyText(topicEchoText(state.latest.get(info.name), Infinity));
    toast(ok ? tr('Message copied: %s', info.name) : tr('Copying failed'), 4000, ok);
  });
  echoHead.append(document.createTextNode(tr('Last message') + ' · '), pause, document.createTextNode(' ' + tr('Pause')), copy);
  const echo = document.createElement('pre');
  echo.id = 'topic-modal-echo';
  echo.className = 'topic-modal-echo';
  body.append(echoHead, echo);
  updateTopicEcho(true);
}

// http://<로봇 IP> 처럼 보안 컨텍스트가 아니면 navigator.clipboard 가 없다 → 숨긴 textarea 로 복사
async function copyText(text) {
  try {
    if (navigator.clipboard && window.isSecureContext) {
      await navigator.clipboard.writeText(text);
      return true;
    }
  } catch { /* 아래 방법으로 */ }
  const area = document.createElement('textarea');
  area.value = text;
  area.style.position = 'fixed';
  area.style.opacity = '0';
  document.body.append(area);
  area.select();
  const ok = document.execCommand('copy');
  area.remove();
  return ok;
}

// limit = Infinity (복사): 배열 · 소수를 줄이지 않고 전부. 바이트 배열 (영상 · 클라우드) 만 크기로
function topicEchoText(value, limit = 40000) {
  if (value === undefined) return tr('(no message yet: they arrive while subscribed is on)');
  if (value === null) return tr('(the browser cannot decode this type)');
  // String 토픽의 JSON 은 풀어서 보여 준다 (diagnostics 상태 · 노드 상태 JSON 등)
  if (typeof value.data === 'string' && Object.keys(value).length === 1) {
    try { value = { data: JSON.parse(value.data) }; } catch { /* 글자 그대로 */ }
  }
  const text = JSON.stringify(value, (key, v) => {
    if (ArrayBuffer.isView(v)) return `<${v.length} bytes>`;  // to_json (json_bytes) 과 같은 꼴
    if (limit !== Infinity && Array.isArray(v) && v.length > 32) return [...v.slice(0, 32), tr('… %s in total', v.length.toLocaleString())];
    if (limit !== Infinity && typeof v === 'number' && !Number.isInteger(v)) return Number(v.toPrecision(6));
    return v;
  }, 2);
  return text.length > limit ? `${text.slice(0, limit)}\n… ${tr('(only the start of %s characters)', text.length.toLocaleString())}` : text;
}

function updateTopicEcho(force = false) {
  if (!openTopicName || (topicEchoPaused && !force)) return;
  const echo = $('topic-modal-echo');
  if (echo) echo.textContent = topicEchoText(state.latest.get(openTopicName));
}
setInterval(updateTopicEcho, 500);

function refreshOpenTopicModal() {
  if (!openTopicName) return;
  const info = topicCatalog.get(openTopicName);
  renderTopicModal(info || { name: openTopicName });
}

function updateTopicEntry(entry) {
  const info = entry.info;
  entry.row.classList.toggle('off', !info.subscribed);
  entry.checkbox.checked = Boolean(info.subscribed);
  entry.name.textContent = info.name;
  entry.name.title = info.name;
  entry.meta.textContent = topicMetaText(info);
  entry.meta.classList.toggle('attention', Boolean(info.attention));
  entry.row.title = `${info.name}\n${topicMetaText(info)} · ${info.qos || 'default'}${info.stats ? `\n${info.stats}` : ''}`;
  const stats = state.stats.get(info.name);
  entry.hz.textContent = stats && stats.hz ? stats.hz.toFixed(1) : '-';
}

function createTopicEntry(info) {
  const row = document.createElement('div');
  row.className = 'topic';
  row.dataset.topic = info.name;
  const main = document.createElement('div');
  main.className = 'topic-main';
  const checkbox = document.createElement('input');
  checkbox.type = 'checkbox';
  checkbox.checked = Boolean(info.subscribed);
  checkbox.title = tr('Subscribe on or off');
  const name = document.createElement('span');
  name.className = 'name';
  const hz = document.createElement('span');
  hz.className = 'hz';
  const meta = document.createElement('span');
  meta.className = 'meta';
  main.append(checkbox, name, hz, meta);
  row.append(main);
  const entry = { info, row, checkbox, name, hz, meta };
  topicEntries.set(info.name, entry);

  checkbox.addEventListener('change', async () => {
    const target = checkbox.checked;
    rememberTopicOff(info.name, !target);
    checkbox.disabled = true;
    try {
      const response = await rpc(target ? 'topic/subscribe' : 'topic/unsubscribe',
                                 { name: info.name });
      if (!response.ok) throw new Error(response.error || 'topic subscription failed');
      info.subscribed = target;
      const catalog = topicCatalog.get(info.name);
      if (catalog) catalog.subscribed = target;
      updateTopicEntry(entry);
    } catch (error) {
      checkbox.checked = !target;
      toast(`topic ${info.name}: ${error.message}`);
    } finally {
      checkbox.disabled = false;
      refreshTopics();
    }
  });

  main.addEventListener('click', (event) => {
    if (event.target === checkbox) return;
    openTopicModal(topicCatalog.get(info.name) || info);
  });

  updateTopicEntry(entry);
  return entry;
}

function insertTopicEntry(entry) {
  const container = $('topics');
  const name = entry.info.name;
  const siblings = [...container.querySelectorAll('.topic')];
  const next = siblings.find((row) => String(row.dataset.topic).localeCompare(name) > 0);
  if (next) container.insertBefore(entry.row, next);
  else container.append(entry.row);
}

// 사용자가 끈 topic 은 새로고침 · 재연결 뒤에도 꺼 둔다 (플러그인이 다시 구독해도 끈다)
const topicsOff = () => new Set(urlState.list('topicsoff'));
function rememberTopicOff(name, off) {
  const set = topicsOff();
  if (off) set.add(name); else set.delete(name);
  urlState.setList('topicsoff', set);
}

function renderTopics(topics) {
  const off = topicsOff();
  for (const info of topics) {
    if (!info.subscribed || !off.has(info.name)) continue;
    info.subscribed = false;  // 화면은 바로 꺼진 것으로, 게이트웨이에도 끈다
    rpc('topic/unsubscribe', { name: info.name }).catch(() => {});
  }
  const ordered = [...topics].sort((a, b) => String(a.name).localeCompare(String(b.name)));
  const signature = ordered
      .map((info) => `${info.name}:${info.kind}:${info.source}:${info.subscribed ? 1 : 0}:${info.qos || ''}`)
      .join('|');
  topicCatalog.clear();
  for (const info of ordered) topicCatalog.set(info.name, info);
  if (signature === topicsSignature) {
    for (const info of ordered) {
      const entry = topicEntries.get(info.name);
      if (entry) {
        entry.info = info;
        updateTopicEntry(entry);
      }
    }
    refreshOpenTopicModal();
    return;
  }
  topicsSignature = signature;
  const container = $('topics');
  container.replaceChildren();
  topicEntries.clear();
  for (const info of ordered) {
    const entry = createTopicEntry(info);
    container.append(entry.row);
  }
  refreshOpenTopicModal();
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
  // 화면의 보기 상태를 주소에 읽고 쓴다 (url_state.js): get · set · list · setList · flag · setFlag. init 에서 한 번은 읽어야 그 이름이 주소에 남는다
  urlState,
  onTopic,
  // 지도 위에 덧그린다: { key, label, visible, draw2d(ctx, { worldToScreen, screenToWorld, scale }), draw3d(ctx, { project3d }) }
  //   key·label을 주면 Displays에 켜고 끄는 칸이 생긴다 (visible: 처음 켜짐 여부, 기본 true · color: 범례 색 CSS). tool 도 주면 3D·Map 위쪽 토글 버튼도 생긴다
  //   order (2D 그리는 순서, 작을수록 먼저 · 기본 60) · order3d (3D, 기본 order) · bounds() → {minX, minY, maxX, maxY} (Fit 이 맞춘다)
  //   draw 없이 key·label·tool 만 주면 다른 표시가 읽는 켜고 끄기 칸만 생긴다 (예: URDF visual · collision)
  // 지도 출처: undefined (로봇마다 자기 지도) · 로봇 꼬리표 (그 로봇 지도만) · 'static' (로봇 지도는 안 그린다 — once 표시가 그린다)
  //   overlay.mapLayer: 지도 표시 (지도 출처만 그린다) · overlay.once: 로봇마다가 아니라 한 번만 그린다
  setMapSource(source) { mapSource = source || source === 'static' ? source : undefined; },
  mapSource() { return mapSource; },
  // 2D · 3D 화면 오른쪽 아래에 얹는다 (지도 고르기 같은 화면 전체 설정). 로봇이 붙어 있을 때만 보인다
  // 2D · 3D 왼쪽 아래 로봇 줄마다 덧붙인다: fn(origin) → { note, tone ('base' | 'same' | 'other'), action: { label, title, run } }
  setViewRobotExtra(fn) { viewRobotExtra = fn; viewRobotsSignature = ''; renderViewRobots(); },
  //   mode '3d' = 3D 화면의 점 크기 줄에 (3D 그림의 설정, 로봇이 없어도 보인다)
  addSceneControl(element, mode) { if (mode === '3d') controls3d.prepend(element); else document.getElementById('view-map')?.append(element); renderViewRobots(); },
  addOverlay(overlay) {
    if (overlay.key && !(overlay.key in state.settings)) {
      displayDefaults.set(overlay.key, overlay.visible !== false);
      state.settings[overlay.key] = urlState.flag('displays', overlay.key, overlay.visible !== false);
      addDisplay(overlay.key, overlay.label || overlay.key, overlay.color, overlay.topics);
    }
    if (overlay.key && overlay.tool) addViewToolButton(overlay.tool, overlay.key);  // 3D·Map 위쪽 토글 버튼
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
  onEvent,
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
  //   targets(): 대상 꼬리표들 "이름#id" · reference(): 기준 ★ (= focusRobot) · rpcTargets: 대상 모두에게 같은 rpc
  //   noteReferenceOnly('목표'): 대상이 여럿일 때 "→ ★ 에게만" 알림 · 바뀌면 'robot-targets' 이벤트 (기준이 바뀌면 'robot-focus' 도)
  targets: () => targetOrigins(),
  reference: () => state.focus,
  isTarget: (origin) => targetOrigins().includes(origin),
  setTarget: setTargeted,
  selectAllTargets,
  selectNoTargets,
  targetsText,
  rpcTargets,
  noteReferenceOnly,
  setRobotLinks(map) { robotLinks = map instanceof Map ? map : new Map(); renderTargetMenu(); },
  sendString,
  addHint(text) { pluginHints.push(text); renderHint(); },  // 2D · 3D 화면 안내 줄 끝에 붙인다 (예: 텔레옵의 'WASD teleop')
  sendJointState,
  // 바이너리 토픽 보내기 (kind = net_protocol Kind 번호, payload = Writer 로 만든 바이트)
  sendBinary,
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
  },
  armPoints,
  urdfJointAxes,
  urdfBoxes,
  urdfPrimitives,
  urdfLinkFrames,
  // base_link 기준 링크 4x4 변환 (행 우선). 관절 상태가 반영된다. 없으면 null
  urdfLinkTransform(name) { const transforms = urdfTransforms(); return transforms ? transforms.get(name) || null : null; },
  urdfMeshItems,
  urdfVisuals,
  urdfPosedLinks,
  urdfArmOrigin,
  urdfWorkspace,
  isArmLink,
  settings: state.settings,
  // 가운데 화면 탭. 로봇 여럿이면 화면 안 (왼쪽 아래) 에 로봇 상자가 저절로 붙는다 —
  //   robots: 'scene' (2D · 3D: 체크 = 그리기 · 이름 = 대상) · 'target' (기본: 이름 = 이 화면이 보일 로봇 · 명령 대상) ·
  //   'none' (로봇 목록 자체를 보이는 탭: Robots · Apps)
  //   closable (기본 true): 탭에 × (닫으면 탭만 숨고 패널은 그대로 — 탭 줄 끝 "+ ▾" 에서 다시 연다). 마지막 남은 보기는 닫지 않는다.
  //   못 닫게 할 때만 closable: false. 열림 · 닫힘은 주소에 남는다 (열쇠 key, 기본 id)
  //   open: false = 처음엔 닫힌 채 ("+ ▾" 에만 — 로봇별 뷰 등). tools: true = 코어 2D · 3D 토글 줄 · [{ label, key }] = 이 뷰만의 토글 줄
  addView({ id, title, robots: robotsMode, closable = true, open = true, tools = (id || title) === 'moveit', key }) {
    const viewId = id || title;
    if (!viewId) {
      throw new Error('addView: an id is needed');
    }
    if (viewRegistry.has(viewId)) {
      return viewRegistry.get(viewId);
    }
    const tab = document.createElement('button');
    tab.type = 'button';
    tab.className = 'view-tab';
    tab.dataset.view = viewId;
    tab.append(document.createTextNode(title || viewId));
    const panel = document.createElement('div');
    panel.className = 'view-panel';
    $('view-tab-list').append(tab);
    $('view-panels').append(panel);
    const storeKey = key || viewId;
    const view = {
      id: viewId,
      key: storeKey,
      title: title || viewId,
      tab,
      panel,
      robots: robotsMode,
      closable,
      standardOpen: open,
      closed: closable && !urlState.flag('views', storeKey, open),
      tools,
      activate() { activateView(viewId); },
      open(activate = true) { setViewClosed(view, false); if (activate) activateView(viewId); },
      close() {
        if (!closable) return;
        if (![...viewRegistry.values()].some((other) => other !== view && !other.closed)) { toast(tr('The last view stays open. Open another one with + ▾ first.')); return; }
        setViewClosed(view, true);
      },
      setTitle(text) { view.title = text; tab.firstChild.nodeValue = text; },
    };
    tab.hidden = view.closed;
    if (closable) {
      const close = document.createElement('span');
      close.className = 'view-tab-close';
      close.textContent = '×';
      close.title = tr('Close this view (open it again with + ▾)');
      close.addEventListener('click', (event) => { event.stopPropagation(); view.close(); });
      tab.append(close);
    }
    if (Array.isArray(tools)) for (const tool of tools) addViewToolButton(tool.label, tool.key, viewId);
    tab.addEventListener('click', view.activate);
    viewRegistry.set(viewId, view);
    return view;
  },
  // 장면 뷰 (멀티 로봇 ws — 코어 2D · 3D 가 없을 때): 코어 2D (mode 'map') · 3D (mode '3d') 화면을 그리는 탭 "2D 맵" · "3D 맵".
  //   그리는 로봇 = 헤더에서 고른 대상 (기준 ★ = 따라가기). 로봇마다 따로 여는 뷰는 없다. closable · open: addView 와 같다
  addSceneView({ mode, title, closable = true, open = true }) {
    const id = `${mode}@*`;
    if (viewRegistry.has(id)) return viewRegistry.get(id);
    sceneViews.set(id, mode);
    return host.addView({ id, title: title || (mode === '3d' ? tr('3D map') : tr('2D map')), closable, open, tools: true });
  },
  removeView(id) {
    const view = viewRegistry.get(id);
    if (!view) return;
    const sceneMode = sceneViews.get(id);
    if (sceneMode && sceneHolders[sceneMode] === view.panel) moveScene(sceneMode, sceneHomes[sceneMode]);  // 화면을 원래 자리로
    sceneViews.delete(id);
    viewRegistry.delete(id);
    view.tab.remove();
    view.panel.remove();
    if (activeView === id) activateNextView();
    scheduleUrlState();
  },
  setFocusRobot,  // 기준 ★ 바꾸기 (대상이 아니면 대상에도)
  focusRobot: () => state.focus,  // 기준 ★ (화면 · 한 로봇에게만 가는 명령이 그 로봇 것) 의 꼬리표 "이름#id" ('' = 로봇 없음)
  // 붙은 로봇들: [{ origin: "이름#id", name, id, visible, label }] — 이름이 같아도 id 로 가른다
  robots: () => allApps().map(({ origin, name, id, visible }) => ({ origin, name, id, visible, label: robotLabel(origin) })),
  robotLabel,
  // 그 App 을 2D · 3D 에 그리나 (왼쪽 Apps 의 체크와 같은 값 — 주소에 남는다)
  setRobotVisible(origin, on) {
    const robot = robots.get(origin);
    if (!robot) return;
    robot.visible = !!on;
    saveRobotDisplays(robot);
    robotPanelsBuilt = '';
    renderRobotPanels();
  },
  // 표시의 draw2d · draw3d 안: 지금 그리는 로봇 { origin, name, id } (로봇 구분 없는 데이터면 null) — 플러그인이 로봇마다 쌓는 값 (지나온 길 …) 의 열쇠
  drawingRobot: () => drawingRobot && { origin: drawingRobot.origin, name: drawingRobot.name, id: drawingRobot.id },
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
    if (!found) toast(tr('This needs a plugin: %s. Add it to the viz.', why ? `${name} (${why})` : name));
    return found || null;
  },
  //   view(id): 가운데 화면 탭 { id, tab, panel, activate() } — 코어 2D 는 'map', 3D 는 '3d', 로봇 뷰는 'map@이름#id' · '3d@…'
  view(id) { return viewRegistry.get(id) || null; },  views() { return [...viewRegistry.values()]; },
  controlPanel: () => $('control-panel-panels'),
  // 오른쪽 패널. 맨 위에 "→ ★ robot1(…) +1" 한 줄 (보낼 곳 — 헤더의 대상 고르기). options:
  //   route: 'reference' (기본 — 이 패널의 값 · 버튼은 기준 ★ 로봇 것: 장치 패널) · 'targets' (명령이 대상 모두에게: Teleop · SLAM · Navigation)
  //   routeNote: 줄 끝에 붙일 설명 (예: '목표 · initialpose 는 ★ 에게만') · allRobots: true = 줄 없음 (모든 로봇을 함께 보이는 패널)
  addPanel(title, options = {}) {
    const section = document.createElement('section');
    section.className = 'panel';
    const heading = document.createElement('h2');
    heading.textContent = title;
    const bodyElement = document.createElement('div');
    bodyElement.className = 'body';
    section.append(heading, bodyElement);
    (currentPluginView ?? $('control-panel-panels')).append(section);
    enhancePanel(section);
    if (!options.allRobots) addRouteLine(bodyElement, options.route === 'targets', options.routeNote || '');
    return bodyElement;
  },
  addRow(parent, left, right) {
    const row = document.createElement('div');
    row.className = 'field';
    const label = document.createElement('label');
    label.textContent = left;
    const value = document.createElement('div');
    value.className = 'value';
    if (right !== undefined) value.textContent = right;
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
  let hidden = urlState.get(side) === '0';
  apply(hidden);
  button?.addEventListener('click', () => {
    hidden = !hidden;
    apply(hidden);
    urlState.set(side, hidden ? '0' : null);
  });
}

if (urlState.get('follow') === '0' && $('follow')) $('follow').checked = false;

// [key, 이름, 범례 색 (CSS background)] — 코어는 격자만. 나머지는 플러그인 (host.addOverlay)
const displays = [
  ['grid', tr('Grid'), '#3a4352'],
];

// 3D 점 크기 배수 (3D 화면의 슬라이더, 주소의 dots). shortcut: WebGL 이 없을 때의 CPU 그리기는 안 따른다
let pointScale = clamp(urlState.numbers('dots')?.[0] ?? 1, 0.25, 4);

// topics: 이 표시가 그리는 토픽들 — 있으면 왼쪽 Displays 가 아니라 App 아래 그 토픽 줄의 "표시" 토글로 켜고 끈다 (App 마다). 없으면 (Grid …) Displays 에
function addDisplay(key, label, color, topics = []) {
  displayList.push({ key, label, color, topics });
  for (const topicName of topics) {
    if (!displayTopics.has(topicName)) displayTopics.set(topicName, new Set());
    displayTopics.get(topicName).add(key);
  }
  renderRobotPanels();
  const wrapper = document.createElement('label');
  const checkbox = document.createElement('input');
  checkbox.type = 'checkbox';
  checkbox.checked = state.settings[key];
  checkbox.dataset.key = key;
  checkbox.addEventListener('change', () => {
    state.settings[key] = checkbox.checked;
    syncViewTools();
    scheduleUrlState();
  });
  const swatch = document.createElement('span');  // 범례: 지도에서 이 색으로 그린다
  swatch.style.cssText = 'display:inline-block;width:16px;height:6px;border-radius:2px;margin:0 6px 0 2px;vertical-align:middle;flex:none';
  if (color) swatch.style.background = color;
  wrapper.append(checkbox, swatch, document.createTextNode(label));
  if (!topics.length) $('displays').append(wrapper);  // 토픽이 있는 표시는 App 아래 토픽 줄에서 (전체 켜짐은 그대로 둔다)
}
for (const [key, label, color] of displays) addDisplay(key, label, color);

function updateTopicRow(topicName, kind) {
  let entry = topicEntries.get(topicName);
  if (!entry) {
    const info = topicCatalog.get(topicName) || {
      name: topicName,
      kind,
      source: 'live',
      subscribed: true,
      qos: 'default',
    };
    entry = createTopicEntry(info);
    if (!topicCatalog.has(topicName)) topicCatalog.set(topicName, info);
    insertTopicEntry(entry);
  }
  const stats = state.stats.get(topicName);
  entry.hz.textContent = receivingText(topicName) || (stats && stats.hz ? stats.hz.toFixed(1) : '-');
  if (openTopicName === topicName && performance.now() - modalLastUpdate > 500) {
    modalLastUpdate = performance.now();
    const info = topicCatalog.get(topicName);
    if (info) renderTopicModal(info);
  }
}

function handleFrame(buffer) {
  if (new Uint8Array(buffer, 0, 1)[0] === PART && !(buffer = joinPart(buffer))) return;
  let frame;
  try {
    frame = decodeFrame(buffer);
  } catch (error) {
    console.error('frame decode', error);
    return;
  }
  if (frame.type === RPC_MESSAGE) return settleRpc(frame.id, frame.value);
  if (frame.type !== 1) return;
  if (!frame.origin && selfOrigin) frame.origin = selfOrigin;  // viz 자신이 낸 것: App 목록 · 대상 고르기에 viz 도 App 하나로
  if (joining?.topic === frame.topic && (!joining.origin || joining.origin === frame.origin)) joining = null;  // 보내던 것을 버리고 새 것을 통째로 보냈다
  const focused = isFocused(frame.origin);
  if (focused) {
    state.robotConnected = true;
    updateRobotStatus();
  }
  sharedLatest.set(frame.topic, frame.value);
  const robot = frame.origin ? robotOf(frame.origin) : null;
  if (robot) {
    robot.latest.set(frame.topic, frame.value);
    robot.at = performance.now();
    let robotStats = robot.stats.get(frame.topic);
    if (!robotStats) robot.stats.set(frame.topic, (robotStats = { count: 0, countAtTick: 0, hz: 0 }));
    robotStats.count += 1;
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
    if (robot) applyTransforms(frame.value.transforms, robot.tf);  // 로봇마다 따로 (로봇마다 odom → base_link 가 있다)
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
  if (now - robotStatsTick >= 1000) {  // 로봇마다 토픽 Hz (왼쪽 Robots)
    const elapsed = (now - robotStatsTick) / 1000;
    robotStatsTick = now;
    for (const robot of robots.values()) {
      for (const stats of robot.stats.values()) {
        stats.hz = (stats.count - stats.countAtTick) / elapsed;
        stats.countAtTick = stats.count;
      }
    }
  }
}, 500);
let robotStatsTick = performance.now();

function clearRobotData() {
  joining = null;
  incoming = [];
  sharedLatest.clear();
  state.latestByOrigin.clear();
  state.stats.clear();
  sharedTf.clear();
  robots.clear();
  state.latest = state.focus ? robotOf(state.focus).latest : sharedLatest;
  state.tf = state.focus ? robotOf(state.focus).tf : sharedTf;
  renderRobotPanels();
  for (const entry of topicEntries.values()) {
    entry.hz.textContent = '';
  }
  window.dispatchEvent(new CustomEvent('robot-offline'));
}

function updateRobotStatus() {
  const connected = state.robotConnected;
  $('robot-dot').className = `dot ${connected ? 'on' : 'off'}`;
  $('robot-text').textContent = connected ? tr('robot connected') : tr('robot not connected');
  const overlay = $('offline-overlay');
  if (overlay) overlay.hidden = connected;
}
function updateWsStatus() {
  $('ws-dot').className = `dot ${state.wsOpen ? 'on' : 'off'}`;
  $('ws-text').textContent = state.wsOpen ? tr('viz connected') : tr('viz not connected');
}

let connectedBefore = false, robotWasAway = false;
function connect() {
  const scheme = location.protocol === 'https:' ? 'wss' : 'ws';
  const socket = new WebSocket(`${scheme}://${location.host}/ws?parts=1`);
  socket.binaryType = 'arraybuffer';
  state.ws = socket;
  socket.onopen = () => {
    state.wsOpen = true;
    updateWsStatus();
    tellListening();
    if (connectedBefore) {  // 재연결 (시뮬레이터·게이트웨이가 껐다 켜졌다): 게이트웨이의 topic 등록이 비었을 수 있다 → 플러그인이 등록했던 것을 다시 등록
      for (const params of registeredTopics.values()) {
        rpc('topic/register', params).catch(() => {});
      }
    }
    connectedBefore = true;
    rpc('viz/self').then((self) => { if (self?.name && self?.id) selfOrigin = `${self.name}#${self.id}`; }).catch(() => {});
    while (sendOutbox.length > 0) {
      socket.send(sendOutbox.shift());
    }
    while (textOutbox.length > 0) {
      socket.send(textOutbox.shift());
    }
    setTimeout(refreshTopics, 0);
  };
  socket.onclose = () => {
    state.wsOpen = false;
    state.robotConnected = false;
    clearRobotData();
    for (const pending of rpcPending.values()) {
      clearTimeout(pending.timer);
      pending.reject(new Error('websocket closed'));
    }
    rpcPending.clear();
    updateWsStatus();
    updateRobotStatus();
    // viz 를 다시 켜면 세션이 끝난다 → PIN 화면으로
    fetch('/builtin_views.json', { cache: 'no-store' }).then((response) => { if (response.status === 401) location.reload(); }).catch(() => {});
    setTimeout(connect, 1000);
  };
  socket.onerror = () => socket.close();
  socket.onmessage = (event) => {
    if (typeof event.data === 'string') {
      try {
        const message = JSON.parse(event.data);
        if (message.id !== undefined && rpcPending.has(message.id)) {
          settleRpc(message.id, message.ok ? message.result ?? {} : null, message.error);
          return;
        }
        if (typeof message.event === 'string') {
          for (const callback of eventHandlers.get(message.event) || []) {
            try { callback(message.params ?? {}); } catch (error) { console.error(error); }
          }
          return;
        }
        if (message.type === 'incoming') {
          for (const { topic: name } of incoming) updateTopicRow(name, 0);
          incoming = message.items;
          for (const { topic: name } of incoming) updateTopicRow(name, 0);
          return;
        }
        if (message.type === 'changed') return forgetLatest(message.topic, message.origin);
        if (message.type === 'robot') {
          const connected = Boolean(message.connected);
          if (!connected) clearRobotData();
          else if (robotWasAway) tellListening(true);
          robotWasAway = !connected;
          state.robotConnected = connected;
          updateRobotStatus();
        }
      } catch (error) { console.error(error); }
      return;
    }
    handleFrame(event.data);
  };
}
updateWsStatus();
updateRobotStatus();
connect();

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
new ResizeObserver(() => renderViewRobots()).observe(controls3d);  // 줄이 커지면 (토픽 칸을 펼침 · 좁은 화면) 지도 고르기 · App 상자를 그 위로 민다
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
    urlState.set('dots', pointScale === 1 ? null : pointScale);
  });
  wrapper.append(document.createTextNode(tr('Point size')), slider, value);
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
buildViewTools();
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
function followedRobot() {
  if (state.focus) return robotOf(state.focus);
  return drawnRobots()[0] || null;
}
// 로봇 여럿을 같이 그릴 때 로봇 위에 이름표 (같은 이름이면 id 도)
let placedTags = [];  // 이번 그림에 놓은 이름표 (겹치면 위로 올린다)
function drawRobotTag(ctx, project) {
  const pose = robotPose();
  if (!pose || !drawingRobot) return;
  const projected = project(pose.x, pose.y, robotHeight() + 0.45);
  if (!projected) return;
  const at = { x: projected.x, y: projected.y };
  while (placedTags.some((tag) => Math.abs(tag.x - at.x) < 90 && Math.abs(tag.y - at.y) < 14)) at.y -= 15;
  placedTags.push(at);
  // 기준 ★ = 초록 "★ 이름", 다른 대상 = 굵게 + 테두리 상자, 대상 아님 = 흐리게
  const reference = drawingRobot.origin === state.focus;
  const targeted = reference || targetOrigins().includes(drawingRobot.origin);
  const text = (reference ? '★ ' : '') + robotLabel(drawingRobot.origin);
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
function drawRobotReadout(ctx, cursor = null) {
  const inMap = lookup('map', 'base_link');  // map → odom 이 없으면 (SLAM idle) odom 자리로, 그렇다고 적는다
  const pose = inMap || lookup('odom', 'base_link') || robotPose();
  const parts = [];
  if (pose) parts.push(`${state.focus ? `★ ${robotLabel(state.focus)}` : tr('robot')}${inMap ? '' : ' (odom)'}  x ${pose.x.toFixed(2)}  y ${pose.y.toFixed(2)}  z ${(pose.z || 0).toFixed(2)} m  yaw ${(pose.yaw * 180 / Math.PI).toFixed(0)}°`);
  if (cursor) parts.push(tr('cursor %s, %s', cursor.x.toFixed(2), cursor.y.toFixed(2)));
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
    const pose = withRobot(followedRobot(), robotPose);
    if (pose) {
      camera3d.tx += (pose.x - camera3d.tx) * 0.05;
      camera3d.ty += (pose.y - camera3d.ty) * 0.05;
      const height = withRobot(followedRobot(), robotHeight), step = (height - (followedHeight ?? height)) * 0.05;
      followedHeight = (followedHeight ?? height) + step;
      raise3d(step);
    }
  }
  draw3dGrid();
  // 표시 (플러그인): order3d (없으면 order) 순서로
  const info = { project3d, camera: camera3d, width, height };
  info.drawPoints = (points) => drawPoints(context3d, points, { ...info, robot: drawingRobot?.origin, pointScale });
  placedTags = [];
  // 표시마다 모든 로봇 (그 로봇의 값 · tf 로): 지도를 모두 깐 뒤 로봇 모양을 올린다 — 로봇마다 다 그리면 뒤 로봇의 지도가 앞 로봇을 가린다
  const drawn3d = drawnRobots();
  for (const overlay of sortedOverlays('order3d')) {
    if (overlay.once) { try { overlay.draw3d?.(context3d, info); } catch (error) { console.error('overlay3d', error); } continue; }
    for (const robot of overlayRobots(overlay, drawn3d)) withRobot(robot, () => {
      if (overlay.key && !state.settings[overlay.key]) return;
      try { overlay.draw3d?.(context3d, { ...info, robot: robot?.origin }); } catch (error) { console.error('overlay3d', error); }
    });
  }
  if (robots.size > 1) for (const robot of drawnRobots()) withRobot(robot, () => drawRobotTag(context3d, (x, y, z) => project3d(x, y, z)));  // 이름표는 맨 위에 (뒤 로봇의 지도가 가리지 않게)
  withRobot(followedRobot(), () => drawRobotReadout(context3d));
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
  if (!state.robotConnected) {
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
  if ($('follow').checked) {
    const pose = withRobot(followedRobot(), robotPose);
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
  const drawn2d = drawnRobots();
  for (const overlay of sortedOverlays('order')) {
    if (overlay.once) { try { overlay.draw2d?.(context, info); } catch (error) { console.error('overlay', error); } continue; }
    for (const robot of overlayRobots(overlay, drawn2d)) withRobot(robot, () => {
      if (overlay.key && !state.settings[overlay.key]) return;
      try { overlay.draw2d?.(context, info); } catch (error) { console.error('overlay', error); }
    });
  }
  if (robots.size > 1) for (const robot of drawnRobots()) withRobot(robot, () => drawRobotTag(context, (x, y) => worldToScreen(x, y)));  // 이름표는 맨 위에
  withRobot(followedRobot(), () => drawRobotReadout(context, mapCursor));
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
    const label = tr(entry.title || entry.name);
    const tab = document.createElement('button');
    tab.type = 'button';
    tab.className = 'plugin-tab';
    tab.dataset.tab = entry.name;
    tab.textContent = label;
    tab.title = label;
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
      if (typeof module.init === 'function') registered.api = (await module.init(host, entry)) ?? null;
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
    const requestedTab = urlState.get('tab');
    firstControlTab = views[0].tab.dataset.tab;
    activate(views.find((item) => item.tab.dataset.tab === requestedTab) || views[0]);
  }

  // 플러그인이 만든 view 탭까지 모두 등록된 뒤 요청한 view를 연다.
  const requestedView = urlState.get('view');
  if (requestedView && viewRegistry.has(requestedView)) {
    activateView(requestedView);
  } else if (!activeView) {
    activateNextView();  // 코어 뷰가 없거나 닫혔으면 처음 등록된 열린 뷰
  }
  urlStateReady = true;
  scheduleUrlState();
  urlState.start();
  await refreshTopics();
  setInterval(refreshTopics, 5000);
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

{
  const modal = $('topic-modal');
  const close = $('topic-modal-close');
  if (modal) {
    modal.addEventListener('click', (event) => {
      if (event.target === modal) closeTopicModal();
    });
  }
  if (close) {
    close.addEventListener('click', closeTopicModal);
  }
  document.addEventListener('keydown', (event) => {
    if (event.key === 'Escape' && openTopicName) closeTopicModal();
  });
}
translatePage();
languageSelect($('language'));
if (languageProblem) toast(languageProblem, 15000);
for (const section of document.querySelectorAll('#left > .panel')) {
  enhancePanel(section);
}
loadPlugins();

// 카메라 자리 (3D cam3 · 2D cam2) 와 따라가기: 손을 뗀 때 적는다. 따라가는 동안에는 보는 점을 적지 않는다 (로봇이 정한다)
{
  const round = (value) => +value.toFixed(3), home3d = '-0.55,0.62,2.4,0';
  const [yaw, pitch, distance, tz, tx = 0, ty = 0] = urlState.numbers('cam3') ?? [];
  if (tz !== undefined) Object.assign(camera3d, { yaw, pitch: clamp(pitch, 0.12, 1.25), distance: clamp(distance, 0.15, 12), tz: clamp(tz, -2, 15), tx, ty });
  if (tz !== undefined && !$('follow').checked) followedHeight = null;
  const [scale, cx = 0, cy = 0] = urlState.numbers('cam2') ?? [];
  if (scale !== undefined) Object.assign(view, { scale: clamp(scale, 5, 4000), cx, cy });
  const remember = () => {
    const follow = $('follow').checked, at = (x, y) => (follow || (!round(x) && !round(y)) ? [] : [x, y]);
    const three = [camera3d.yaw, camera3d.pitch, camera3d.distance, camera3d.tz - (follow ? followedHeight : 0), ...at(camera3d.tx, camera3d.ty)].map(round).join(',');
    const two = [view.scale, ...at(view.cx, view.cy)].map(round).join(',');
    urlState.set('follow', follow ? null : '0');
    urlState.set('cam3', three === home3d ? null : three);
    urlState.set('cam2', two === '60' ? null : two);
  };
  for (const target of [canvas, canvas3d]) for (const type of ['pointerup', 'pointercancel', 'wheel', 'dblclick']) target.addEventListener(type, remember);
  $('fit').addEventListener('click', remember);
  $('follow').addEventListener('change', remember);
  window.addEventListener('keyup', (event) => { if (event.key === 'PageUp' || event.key === 'PageDown') remember(); });
}
if (new URLSearchParams(location.search).has('debug')) window.srfViz = { state, robots, host, withRobot, robotPose };  // 개발용: ?debug 일 때만 콘솔에서 코어 상태를 본다
