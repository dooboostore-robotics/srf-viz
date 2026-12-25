// 3D 점 묶음 (지도 · 3D 지도 표면 · 포인트 클라우드) 을 그래픽카드 (WebGL) 로 그린다. 3D 화면의 info.drawPoints 와, 자기 캔버스 · 카메라를 가진 플러그인 탭이 같이 쓴다.
// 투영은 app.js 의 project3d 와 같고, 그린 그림을 context2d 의 그 자리 (표시 순서) 에 겹친다.
//   drawPoints(context2d, points, info) → false (WebGL 이 없거나 컨텍스트를 잃었다 — 부른 쪽이 Canvas 2D 로 그린다) | true | { size: 상자 한 변 m }
//   info: { camera: { yaw, pitch, distance, tx, ty, tz }, width, height (CSS px), robot (로봇 꼬리표 — 여럿이 같은 key 를 쓸 때), pointScale (점 크기 배수) }
//   points: { key (플러그인마다 고유 — GPU 버퍼 자리), xyz: Float32Array (x y z …), color: Uint8Array (r g b 또는 r g b a …), channels: 3 | 4, count, frame: {x, y, z, yaw}, size: [k, min, max] — 점 한 변 = clamp(k / 깊이, min, max) px,
//             solid: 앞의 몇 점이 불투명한가 (없으면 다) — 그 뒤 점은 반투명 안개로: 불투명한 점에 가려지지만 서로는 안 가리고 겹쳐 쌓이며, 둥글게 가장자리가 옅어진다,
//             style: 'Points' (기본) | 'Boxes' (RViz 의 말) | 'Voxels' (칸마다 테두리도), boxSize: 상자 한 변 m (0 · 없음 = 자동), minPoints: 점이 이만큼 든 칸만 (없으면 1) }
//   GPU 버퍼 · 상자는 배열 객체가 바뀔 때만 다시 만든다 — 새 메시지가 올 때만 새 배열을 넘긴다
import type { Boxes } from './point_boxes.ts';

// 3D 화면의 카메라 · 물체의 자리
export interface Camera { yaw: number; pitch: number; distance: number; tx: number; ty: number; tz?: number }
export interface View3d { camera: Camera; width: number; height: number; robot?: string; pointScale?: number }
export interface Frame { x?: number; y?: number; z?: number; yaw?: number }
export interface Points {
  key: string;
  xyz: Float32Array;
  color: Uint8Array;
  channels?: number;
  count: number;
  frame?: Frame | null;
  size?: readonly number[];
  solid?: number;
  style?: string;
  boxSize?: number;
  minPoints?: number;
}

// 정점 셰이더 조각: 투영 (project). 면 (mesh3d.ts) 도 같은 식으로 그린다
export const PROJECT = `
uniform vec4 frame;   // x y yaw z
uniform vec4 camera;  // tx ty yaw pitch
uniform vec4 lens;    // distance · k (= min(w, h) * 0.95) · w · h  (CSS px)
varying vec4 tint;
vec4 project(vec3 position) {
  float c0 = cos(frame.z), s0 = sin(frame.z);
  vec3 p = vec3(frame.x + c0 * position.x - s0 * position.y, frame.y + s0 * position.x + c0 * position.y, frame.w + position.z);
  float dx = p.x - camera.x, dy = p.y - camera.y;
  float cy = cos(camera.z), sy = sin(camera.z), cp = cos(camera.w), sp = sin(camera.w);
  float rx = cy * dx + sy * dy, ry = -sy * dx + cy * dy;
  float depth = ry * sp - p.z * cp + lens.x;
  const float n = 0.08, f = 500.0;
  return vec4(2.0 * lens.y * rx / lens.z, 2.0 * lens.y * (ry * cp + p.z * sp) / lens.w - 0.12 * depth,
              depth * (f + n) / (f - n) - 2.0 * f * n / (f - n), depth);
}`;
const POINT_VERTEX = `
attribute vec3 position;
attribute vec4 color;
uniform vec4 size;    // k min max · 화면 배율 (devicePixelRatio)
${PROJECT}
void main() {
  gl_Position = project(position);
  gl_PointSize = clamp(size.x / gl_Position.w, size.y, size.z) * size.w;
  tint = vec4(color.rgb * color.a, color.a);
}`;
const POINT_FRAGMENT = 'precision mediump float; varying vec4 tint; uniform float soft; void main() { gl_FragColor = tint * (soft > 0.5 ? clamp(1.0 - 2.0 * distance(gl_PointCoord, vec2(0.5)), 0.0, 1.0) : 1.0); }';
// 상자: 면 하나 = 인스턴스 하나. 모서리는 정수 칸 자리에서 셈한다 (이웃 상자와 같은 값 → 가까이 가도 틈이 없다)
const BOX_VERTEX = `
attribute vec3 position;  // 칸
attribute vec4 color;     // r g b · 면 (0..5 = -x +x -y +y -z +z)
attribute vec2 corner;
uniform float box;
varying vec2 inside;      // 면 안의 자리 0..1
${PROJECT}
void main() {
  float side = floor(color.a * 255.0 + 0.5), axis = floor(side / 2.0), plus = side - axis * 2.0;
  vec2 q = plus > 0.5 ? corner : corner.yx;
  vec3 at = position + (axis < 0.5 ? vec3(plus, q) : axis < 1.5 ? vec3(q.y, plus, q.x) : vec3(q, plus));
  gl_Position = project(at * box);
  float shade = axis < 0.5 ? mix(0.80, 0.88, plus) : axis < 1.5 ? mix(0.72, 0.94, plus) : mix(0.60, 1.0, plus);  // 면마다 약한 음영 — src/core/point_boxes.cpp 와 같다
  tint = vec4(color.rgb * shade, 1.0);
  inside = corner;
}`;
// 칸 테두리: 이웃한 같은 쪽 면은 밝기가 같아 한 장으로 붙어 보인다. 면마다 반 픽셀 (가까우면 폭의 1.5 %), 화면에서 3 px 보다 좁은 면은 없이 6 px 부터 다 — src/core/point_boxes.cpp 와 같다
const BOX_FRAGMENT = `#extension GL_OES_standard_derivatives : enable
#ifdef GL_FRAGMENT_PRECISION_HIGH
precision highp float;
#else
precision mediump float;
#endif
varying vec4 tint;
varying vec2 inside;
uniform float rims;
void main() {
  gl_FragColor = tint;
#ifdef GL_OES_standard_derivatives
  vec2 dx = dFdx(inside), dy = dFdy(inside);
  vec2 perPixel = vec2(length(vec2(dx.x, dy.x)), length(vec2(dx.y, dy.y)));
  float narrow = 1.0 / max(perPixel.x, perPixel.y);  // 화면에서 면의 좁은 쪽 폭 (px)
  vec2 toEdge = min(inside, 1.0 - inside) / perPixel;
  if (min(toEdge.x, toEdge.y) < max(0.5, 0.015 * narrow)) gl_FragColor.rgb *= 1.0 - 0.35 * rims * smoothstep(3.0, 6.0, narrow);
#endif
}`;
const SLOT_IDLE_MS = 10000;  // 이만큼 안 그린 상자는 버린다 (떠난 로봇 · 닫은 탭)

export function shaderProgram(gl: WebGLRenderingContext, vertex: string, fragment: string): WebGLProgram {
  const program = gl.createProgram();
  for (const [type, source] of [[gl.VERTEX_SHADER, vertex], [gl.FRAGMENT_SHADER, fragment]] as const) {
    const shader = gl.createShader(type)!;
    gl.shaderSource(shader, source);
    gl.compileShader(shader);
    if (!gl.getShaderParameter(shader, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(shader) ?? '');
    gl.attachShader(program, shader);
  }
  gl.linkProgram(program);
  if (!gl.getProgramParameter(program, gl.LINK_STATUS)) throw new Error(gl.getProgramInfoLog(program) ?? '');
  return program;
}

interface Slot {
  position: WebGLBuffer;
  colors: WebGLBuffer;
  xyz?: Float32Array;
  color?: Uint8Array;
}
interface BoxSlot extends Slot {
  at: number;                                                                                  // 마지막으로 그린 때
  boxSize?: number;
  minPoints?: number;
  size?: number;
  count: number;
  asked: { xyz: Float32Array; color: Uint8Array; boxSize: number; minPoints: number } | null;  // Worker 가 만드는 중
}
type Draw = (context2d: CanvasRenderingContext2D, points: Points, info: View3d) => boolean | { size: number };

function createRenderer(): Draw | null {
  const glCanvas = document.createElement('canvas');
  const gl = glCanvas.getContext('webgl', { alpha: true, premultipliedAlpha: true, antialias: false, depth: true });
  if (!gl) return null;
  let lost = false;
  glCanvas.addEventListener('webglcontextlost', (event) => { event.preventDefault(); lost = true; });
  const build = (vertex: string, fragment: string) => {
    const program = shaderProgram(gl, vertex, fragment);
    const at: Record<string, number> = {}, u: Record<string, WebGLUniformLocation | null> = {};
    for (const name of ['position', 'color', 'corner']) at[name] = gl.getAttribLocation(program, name);
    for (const name of ['frame', 'camera', 'lens', 'size', 'soft', 'box', 'rims']) u[name] = gl.getUniformLocation(program, name);
    return { program, at, u };
  };
  const instancing = gl.getExtension('ANGLE_instanced_arrays');
  gl.getExtension('OES_standard_derivatives');  // 칸 테두리 (없으면 테두리 없이)
  let pointProgram: ReturnType<typeof build>, boxProgram: ReturnType<typeof build> | undefined;
  try {
    pointProgram = build(POINT_VERTEX, POINT_FRAGMENT);
    if (instancing) boxProgram = build(BOX_VERTEX, BOX_FRAGMENT);
  } catch (error) {
    console.warn('3D points: no WebGL shader, drawing on the CPU', error);
    return null;
  }
  const store = (buffer: WebGLBuffer, data: AllowSharedBufferSource) => { gl.bindBuffer(gl.ARRAY_BUFFER, buffer); gl.bufferData(gl.ARRAY_BUFFER, data, gl.STATIC_DRAW); };
  const slots = new Map<string, Slot>();  // points.key 마다 GPU 버퍼 한 벌: 배열이 바뀔 때 (새 메시지) 만 다시 올린다 — 버퍼를 새로 만들지 않아 GPU 메모리가 쌓이지 않는다
  const upload = (points: Points) => {
    let entry = slots.get(points.key);
    if (!entry) slots.set(points.key, (entry = { position: gl.createBuffer(), colors: gl.createBuffer() }));
    if (entry.xyz === points.xyz && entry.color === points.color) return entry;
    store(entry.position, points.xyz);
    store(entry.colors, points.color);
    entry.xyz = points.xyz;
    entry.color = points.color;
    return entry;
  };

  // 상자: Worker 가 만드는 동안 앞의 상자를 (처음이면 점을) 그린다. 한 자리에 한 번에 한 일만 — 그 사이 온 메시지는 마지막 것만
  const boxSlots = new Map<string, BoxSlot>();
  const corners = gl.createBuffer();
  store(corners, new Float32Array([0, 0, 1, 0, 0, 1, 1, 1]));
  let worker: Worker | null = null;
  const startWorker = () => {
    const worker = new Worker(new URL('./point_boxes.js', import.meta.url), { type: 'module' });
    worker.onerror = (event) => console.warn('3D boxes: failed, drawing points', event.message);
    worker.onmessage = ({ data }: MessageEvent<{ key: string; boxes: Boxes }>) => {
      const slot = boxSlots.get(data.key);
      if (!slot) return;
      Object.assign(slot, slot.asked, { asked: null, size: data.boxes.size, count: data.boxes.count });
      store(slot.position, data.boxes.cell);
      store(slot.colors, data.boxes.color);
    };
    return worker;
  };
  const boxesOf = (points: Points, robot?: string) => {
    const key = points.key + ' ' + (robot ?? ''), now = performance.now();
    let slot = boxSlots.get(key);
    if (!slot) {
      for (const [old, other] of boxSlots) if (now - other.at > SLOT_IDLE_MS) gl.deleteBuffer(other.position), gl.deleteBuffer(other.colors), boxSlots.delete(old);
      boxSlots.set(key, (slot = { position: gl.createBuffer(), colors: gl.createBuffer(), at: now, count: 0, asked: null }));
    }
    slot.at = now;
    const boxSize = points.boxSize || 0, minPoints = points.minPoints || 1;
    if (!slot.asked && (slot.xyz !== points.xyz || slot.color !== points.color || slot.boxSize !== boxSize || slot.minPoints !== minPoints)) {
      worker ??= startWorker();
      slot.asked = { xyz: points.xyz, color: points.color, boxSize, minPoints };
      worker.postMessage({ key, xyz: points.xyz, color: points.color, channels: points.channels || 3, count: Math.min(points.solid ?? points.count, points.count), size: boxSize, minPoints });
    }
    return slot.size ? slot : null;
  };

  const attribute = (location: number, buffer: WebGLBuffer, count: number, type: number, normalized: boolean, divisor = 0) => {
    gl.bindBuffer(gl.ARRAY_BUFFER, buffer);
    gl.enableVertexAttribArray(location);
    gl.vertexAttribPointer(location, count, type, normalized, 0, 0);
    instancing?.vertexAttribDivisorANGLE(location, divisor);
  };
  console.info('3D points: WebGL', gl.getParameter(gl.VERSION));
  return (context2d, points, info) => {
    if (lost || gl.isContextLost()) return false;
    if (!points.count) return true;
    const boxes = (points.style === 'Boxes' || points.style === 'Voxels') && boxProgram ? boxesOf(points, info.robot) : null;
    const ratio = window.devicePixelRatio || 1;
    const w = Math.max(1, Math.floor(info.width * ratio)), h = Math.max(1, Math.floor(info.height * ratio));
    if (glCanvas.width !== w || glCanvas.height !== h) { glCanvas.width = w; glCanvas.height = h; }
    gl.viewport(0, 0, w, h);
    gl.clearColor(0, 0, 0, 0);
    gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
    gl.enable(gl.DEPTH_TEST);
    gl.enable(gl.BLEND);
    gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
    const { program, at, u } = boxes ? boxProgram! : pointProgram;
    gl.useProgram(program);
    const f = points.frame || {};
    const cam = info.camera;
    gl.uniform4f(u.frame, f.x || 0, f.y || 0, f.yaw || 0, (f.z || 0) - (cam.tz || 0));
    gl.uniform4f(u.camera, cam.tx, cam.ty, cam.yaw, cam.pitch);
    gl.uniform4f(u.lens, cam.distance, Math.min(info.width, info.height) * 0.95, info.width, info.height);
    if (boxes) {
      attribute(at.position, boxes.position, 3, gl.FLOAT, false, 1);
      attribute(at.color, boxes.colors, 4, gl.UNSIGNED_BYTE, true, 1);
      attribute(at.corner, corners, 2, gl.FLOAT, false);
      gl.uniform1f(u.box, boxes.size!);
      gl.uniform1f(u.rims, points.style === 'Voxels' ? 1 : 0);
      gl.enable(gl.CULL_FACE);
      instancing!.drawArraysInstancedANGLE(gl.TRIANGLE_STRIP, 0, 4, boxes.count);
      gl.disable(gl.CULL_FACE);
      gl.disableVertexAttribArray(at.corner);
    } else {
      const entry = upload(points);
      attribute(at.position, entry.position, 3, gl.FLOAT, false);
      attribute(at.color, entry.colors, points.channels || 3, gl.UNSIGNED_BYTE, true);  // 3 채널이면 a 는 1 로 채워진다
      const [k, min, max] = points.size || [14, 1.5, 4], scale = info.pointScale || 1;
      gl.uniform4f(u.size, k * scale, min * scale, max * scale, ratio);
      const solid = Math.min(points.solid ?? points.count, points.count);
      gl.uniform1f(u.soft, 0);
      if (solid) gl.drawArrays(gl.POINTS, 0, solid);
      if (solid < points.count) {
        gl.depthMask(false);
        gl.uniform1f(u.soft, 1);
        gl.drawArrays(gl.POINTS, solid, points.count - solid);
        gl.depthMask(true);
      }
    }
    context2d.drawImage(glCanvas, 0, 0, info.width, info.height);
    return boxes ? { size: boxes.size! } : true;
  };
}

let renderer: Draw | null | undefined;  // 하나를 같이 쓴다 (브라우저의 WebGL 컨텍스트 수에 한도가 있다)
export function drawPoints(context2d: CanvasRenderingContext2D, points: Points, info: View3d): boolean | { size: number } {
  if (renderer === undefined) renderer = createRenderer();
  return renderer ? renderer(context2d, points, info) : false;
}

// sensor_msgs/PointCloud2 (x y z [rgb]) → null (모양이 다르다) | [보통 점, 표시된 점] — 각각 drawPoints 에 넘길 { xyz, color, channels, count }.
// 표시 = rgb 의 맨 위 바이트가 1 (재구성 노드가 불러온 지도의 점에 적는다). C++ 의 core::decode_points 와 같다. 메시지마다 한 번만 푼다
export interface CloudMessage {
  header: { stamp: number; frame: string };
  width: number;
  height: number;
  fields: { name: string; offset: number; datatype: number; count?: number }[];
  is_bigendian: boolean | number;
  point_step: number;
  data: Uint8Array;
  _points?: PointSet[] | null;
}
export interface PointSet { xyz: Float32Array; color: Uint8Array; channels: number; count: number }
export function decodeCloud(cloud: CloudMessage): PointSet[] | null {
  if (cloud._points !== undefined) return cloud._points;
  cloud._points = null;
  const field = (name: string) => cloud.fields?.find((f) => f.name === name);
  const fx = field('x'), fy = field('y'), fz = field('z'), frgb = field('rgb');
  const count = cloud.width * cloud.height, step = cloud.point_step;
  if (!fx || !fy || !fz || !step || cloud.is_bigendian || cloud.data.length < count * step) return null;
  const view = new DataView(cloud.data.buffer, cloud.data.byteOffset, cloud.data.byteLength);
  const parts = [0, 0];
  if (frgb) for (let i = 0; i < count; ++i) ++parts[view.getUint8(i * step + frgb.offset + 3) ? 1 : 0];
  else parts[0] = count;
  const sets = parts.map((n) => ({ xyz: new Float32Array(n * 3), color: new Uint8Array(n * 3), channels: 3, count: 0 }));
  for (let k = 0; k < count; ++k) {
    const at = k * step;
    const set = sets[frgb && view.getUint8(at + frgb.offset + 3) ? 1 : 0];
    const { xyz, color } = set, i = set.count++ * 3;
    xyz[i] = view.getFloat32(at + fx.offset, true);
    xyz[i + 1] = view.getFloat32(at + fy.offset, true);
    xyz[i + 2] = view.getFloat32(at + fz.offset, true);
    const rgb = frgb ? view.getUint32(at + frgb.offset, true) : 0xb4b4b4;
    color[i] = (rgb >> 16) & 255, color[i + 1] = (rgb >> 8) & 255, color[i + 2] = rgb & 255;
  }
  return (cloud._points = sets);
}
