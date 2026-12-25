// 가우시안 스플랫 (3D Gaussian Splatting, Kerbl 외 2023) 을 그래픽카드 (WebGL 2) 로 그린다: 스플랫마다 화면의 타원 하나, 뒤에서 앞으로 섞는다.
// 투영 · 색 · 알파의 식과 상수는 srf-point-cloud-reconstruction 의 src/splat_math.inl · splat_render.hpp 와 같다 (배운 그림과 같은 그림이 나와야 한다): 하나를 고치면 둘 다.
//   packSplats({ degree, positions, scales, rotations, opacities, harmonics }) → 묶음 (값은 3DGS .ply 에 적힌 꼴 그대로, 배열은 Float32Array)
//   const splats = splatView(canvas, redraw); splats.set(묶음); splats.draw({ rotation, translation, fx, fy, cx, cy })
//     rotation: 카메라 <- map (행 우선 9, 광학 프레임: x 오른쪽 · y 아래 · z 앞), 나머지는 캔버스 화소로. redraw: 새 차례가 나왔으니 다시 그리라는 부름
// 3D 화면에서는: const cloud = new SplatCloud(); cloud.apply(온 PointCloud2); cloud.ready() → 그릴 것이 있으면 true; drawSplats(context2d, cloud, info, { frame }); cloud.clear();
//   PointCloud2 의 칸 이름은 .ply 그대로 (srf-map 의 map_splats_loaded). 한 벌이 메시지 하나로 온다

import type { Camera, CloudMessage, Frame, View3d } from './points3d.ts';

// .ply 에 적힌 꼴 그대로의 값들
export interface SplatArrays { degree: number; positions: Float32Array; scales: Float32Array; rotations: Float32Array; opacities: Float32Array; harmonics: Float32Array }
export interface PackedSplats { count: number; degree: number; words: Uint32Array<ArrayBuffer>; scaleHigh: number; restMost: number }
export interface Pose { rotation: number[]; translation: number[]; fx: number; fy: number; cx: number; cy: number }
type DepthRow = [number, number, number, number];
interface Sorted { room: Uint32Array<ArrayBuffer>; used: number; ms: number }

// 스플랫 하나 = 32 비트 칸 여럿: x y z (float) · 회전 (가장 큰 것을 뺀 셋 10 10 10 + 그 번호 2) · 로그 크기 (10 10 10) · 기본색 (10 10 10) · 불투명도 (8) · 색 나머지 계수 (8 비트씩)
const SCALE_LOW = -9, COLOR_LOW = -1, COLOR_SPAN = 4, FIRST_REST = 7, WIDTH = 2048;
export const restOf = (degree: number) => 3 * ((degree + 1) ** 2 - 1);
export const strideOf = (degree: number) => 4 * Math.ceil((FIRST_REST + Math.ceil(restOf(degree) / 4)) / 4);
const clamp = (v: number, low: number, high: number) => (v > low ? (v < high ? v : high) : low);  // NaN 은 low
const ten = (v: number) => Math.round(clamp(v, 0, 1) * 1023);

export function packSplats({ degree, positions, scales, rotations, opacities, harmonics }: SplatArrays): PackedSplats {
  const count = opacities.length, rest = restOf(degree), each = rest + 3, stride = strideOf(degree), words = new Uint32Array(count * stride), floats = new Float32Array(words.buffer), bytes = new Uint8Array(words.buffer);
  if (positions.length !== count * 3 || scales.length !== count * 3 || rotations.length !== count * 4 || harmonics.length !== count * each) throw new Error('splats: the array lengths do not match');
  let scaleHigh = SCALE_LOW + 1, restMost = 1e-6;
  for (const v of scales) if (v > scaleHigh && v < 20) scaleHigh = v;
  for (let i = 0; i < harmonics.length; ++i) if (i % each > 2 && Math.abs(harmonics[i]) > restMost) restMost = Math.min(Math.abs(harmonics[i]), 8);
  for (let i = 0; i < count; ++i) {
    const w = i * stride, h = i * each, s = (k: number) => ten((scales[i * 3 + k] - SCALE_LOW) / (scaleHigh - SCALE_LOW)), c = (k: number) => ten((0.5 + 0.28209479177387814 * harmonics[h + k] - COLOR_LOW) / COLOR_SPAN);
    for (let k = 0; k < 3; ++k) floats[w + k] = positions[i * 3 + k];
    const q = [0, 1, 2, 3].map((k) => rotations[i * 4 + k]), big = q.reduce((a, v, k) => (Math.abs(v) > Math.abs(q[a]) ? k : a), 0), n = (Math.hypot(...q) || 1) * (q[big] < 0 ? -1 : 1);
    const small = [0, 1, 2, 3].filter((k) => k !== big).map((k) => ten(q[k] / n * Math.SQRT1_2 + 0.5));
    words[w + 3] = small[0] | small[1] << 10 | small[2] << 20 | big << 30;
    words[w + 4] = s(0) | s(1) << 10 | s(2) << 20;
    words[w + 5] = c(0) | c(1) << 10 | c(2) << 20;
    words[w + 6] = Math.round(255 / (1 + Math.exp(-opacities[i])));
    for (let k = 0; k < rest; ++k) bytes[(w + FIRST_REST) * 4 + k] = Math.round((clamp(harmonics[h + 3 + k] / restMost, -1, 1) + 1) * 127);
  }
  return { count, degree, words, scaleHigh, restMost };
}

// 뒤에서 앞으로 (깊이의 계수 정렬). 카메라 뒤는 뺀다. Worker 가 이 함수의 글을 그대로 돌린다: 바깥 것을 쓰지 않는다
export function sortSplats(xyz: Float32Array, [a, b, c, d]: DepthRow, order: Uint32Array): number {
  const count = xyz.length / 3, depth = new Float32Array(count), LEVELS = 65536;
  let low = Infinity, high = -Infinity, used = 0;
  for (let i = 0; i < count; ++i) {
    const z = depth[i] = a * xyz[i * 3] + b * xyz[i * 3 + 1] + c * xyz[i * 3 + 2] + d;
    if (z > 0.1 && z < 1e6) { if (depth[i] < low) low = depth[i]; if (depth[i] > high) high = depth[i]; }
  }
  const start = new Uint32Array(LEVELS + 1), scale = (LEVELS - 1) / Math.max(high - low, 1e-6);
  for (let i = 0; i < count; ++i) if (depth[i] >= low && depth[i] <= high) ++start[1 + ((high - depth[i]) * scale | 0)], ++used;
  for (let i = 0; i < LEVELS; ++i) start[i + 1] += start[i];
  for (let i = 0; i < count; ++i) if (depth[i] >= low && depth[i] <= high) order[start[(high - depth[i]) * scale | 0]++] = i;
  return used;
}

const VERTEX = `#version 300 es
precision highp float;
precision highp int;
precision highp usampler2D;
uniform usampler2D splats;
uniform mat3 turn;      // 카메라 <- map
uniform vec3 move, eye;
uniform vec4 lens;      // fx fy cx cy
uniform vec4 coding;    // 로그 크기의 끝 · 색 나머지의 끝 · 스플랫마다 texel · 색 나머지 계수의 수
uniform vec2 size;
in uint which;
in vec2 corner;         // ±3 시그마
out vec2 inside;
out vec4 tint;
uvec4 texel(int k) { int i = int(which) * int(coding.z) + k; return texelFetch(splats, ivec2(i % ${WIDTH}, i / ${WIDTH}), 0); }
vec3 ten(uint v) { return vec3(v & 1023u, v >> 10 & 1023u, v >> 20 & 1023u) / 1023.0; }
void main() {
  gl_Position = vec4(2.0, 2.0, 2.0, 1.0);  // 안 그린다
  inside = vec2(0.0);
  tint = vec4(0.0);
  uvec4 first = texel(0), second = texel(1);
  vec3 p = uintBitsToFloat(first.xyz), y = turn * p + move;
  if (!(y.z > 0.1)) return;
  vec3 s = exp(${SCALE_LOW}.0 + ten(second.x) * (coding.x - (${SCALE_LOW}.0))), r = (ten(first.w) - 0.5) * 1.4142135624;
  float big = sqrt(max(0.0, 1.0 - dot(r, r)));
  uint at = first.w >> 30;
  vec4 q = at == 0u ? vec4(big, r) : at == 1u ? vec4(r.x, big, r.yz) : at == 2u ? vec4(r.xy, big, r.z) : vec4(r, big);  // w x y z
  mat3 a = turn * mat3(
    1.0 - 2.0 * (q.z * q.z + q.w * q.w), 2.0 * (q.y * q.z + q.w * q.x), 2.0 * (q.y * q.w - q.z * q.x),
    2.0 * (q.y * q.z - q.w * q.x), 1.0 - 2.0 * (q.y * q.y + q.w * q.w), 2.0 * (q.z * q.w + q.y * q.x),
    2.0 * (q.y * q.w + q.z * q.x), 2.0 * (q.z * q.w - q.y * q.x), 1.0 - 2.0 * (q.y * q.y + q.z * q.z));
  a = mat3(a[0] * s.x, a[1] * s.y, a[2] * s.z);
  // 화면의 Σ' = m mᵀ + 0.3. 가운데가 화면 밖인 가까운 스플랫은 1 차 근사가 깨져 화면을 덮는다: 기울기를 가장자리의 값으로 묶는다
  vec2 most = 1.1 * lens.zw / lens.xy, slope = clamp(y.xy / y.z, -most, most);
  vec3 m0 = lens.x / y.z * (vec3(a[0].x, a[1].x, a[2].x) - slope.x * vec3(a[0].z, a[1].z, a[2].z));
  vec3 m1 = lens.y / y.z * (vec3(a[0].y, a[1].y, a[2].y) - slope.y * vec3(a[0].z, a[1].z, a[2].z));
  float s00 = dot(m0, m0) + 0.3, s01 = dot(m0, m1), s11 = dot(m1, m1) + 0.3;
  vec3 c = cross(m0, m1);
  float det = dot(c, c) + 0.3 * (s00 + s11) - 0.09;  // 빼지 않는 꼴: 길쭉한 것이 음수가 되지 않는다
  if (!(det < 1e30)) return;
  vec2 center = lens.xy * y.xy / y.z + lens.zw;
  if (any(greaterThan(abs(center - size * 0.5), size * 0.5 + 3.0 * sqrt(vec2(s00, s11))))) return;
  float wide = (s00 + s11) * 0.5 + length(vec2((s00 - s11) * 0.5, s01)), angle = abs(s01) + abs(s00 - s11) < 1e-9 ? 0.0 : 0.5 * atan(2.0 * s01, s00 - s11);
  vec2 along = vec2(cos(angle), sin(angle)), pixel = center + corner.x * sqrt(wide) * along + corner.y * sqrt(det / wide) * vec2(-along.y, along.x);
  gl_Position = vec4((pixel + 0.5) / size * vec2(2.0, -2.0) + vec2(-1.0, 1.0), 0.0, 1.0);
  inside = corner;
  // 색: 기본 + 보는 방향의 구면 조화
  vec3 rgb = ${COLOR_LOW}.0 + ${COLOR_SPAN}.0 * ten(second.y), d = normalize(p - eye);
  int rest = int(coding.w), used = rest / 3;
  if (used > 0) {
    float b[15];
    b[0] = -0.4886025119 * d.y; b[1] = 0.4886025119 * d.z; b[2] = -0.4886025119 * d.x;
    if (used > 3) {
      b[3] = 1.0925484306 * d.x * d.y; b[4] = -1.0925484306 * d.y * d.z; b[5] = 0.3153915653 * (3.0 * d.z * d.z - 1.0);
      b[6] = -1.0925484306 * d.x * d.z; b[7] = 0.5462742153 * (d.x * d.x - d.y * d.y);
    }
    if (used > 8) {
      b[8] = -0.5900435899 * d.y * (3.0 * d.x * d.x - d.y * d.y); b[9] = 2.8906114426 * d.x * d.y * d.z; b[10] = -0.4570457995 * d.y * (5.0 * d.z * d.z - 1.0);
      b[11] = 0.3731763326 * d.z * (5.0 * d.z * d.z - 3.0); b[12] = -0.4570457995 * d.x * (5.0 * d.z * d.z - 1.0); b[13] = 1.4453057213 * d.z * (d.x * d.x - d.y * d.y);
      b[14] = -0.5900435899 * d.x * (d.x * d.x - 3.0 * d.y * d.y);
    }
    uvec4 have = second;
    int loaded = 1;
    for (int k = 0; k < rest; ++k) {
      int word = ${FIRST_REST} + k / 4;
      if (word / 4 != loaded) { loaded = word / 4; have = texel(loaded); }
      rgb[k / used] += b[k % used] * coding.y * (float(have[word % 4] >> (8 * (k % 4)) & 255u) / 127.0 - 1.0);
    }
  }
  tint = vec4(max(rgb, 0.0), float(second.z & 255u) / 255.0);
}`;
const FRAGMENT = `#version 300 es
precision highp float;
in vec2 inside;
in vec4 tint;
out vec4 color;
void main() {
  float far = dot(inside, inside);
  if (far > 9.0) discard;
  float alpha = tint.a * exp(-0.5 * far);
  color = vec4(tint.rgb * alpha, alpha);
}`;

// WebGL 2 가 없으면 null
export type SplatView = NonNullable<ReturnType<typeof splatView>>;
export function splatView(canvas: HTMLCanvasElement, redraw: () => void) {
  const gl = canvas.getContext('webgl2', { antialias: false, depth: false, preserveDrawingBuffer: true, powerPreference: 'high-performance' });
  if (!gl) return null;
  let program: WebGLProgram, u: Record<string, WebGLUniformLocation | null>, texture: WebGLTexture | null = null, data: PackedSplats | null = null, xyz: Float32Array;
  let worker: Worker | null = null, shown = 0, asked = '', wanted: DepthRow | null = null, busy = false, spare: Uint32Array<ArrayBuffer> | null = null, sortMs = 0;
  const start = () => {
    program = gl.createProgram();
    for (const [type, source] of [[gl.VERTEX_SHADER, VERTEX], [gl.FRAGMENT_SHADER, FRAGMENT]] as const) {
      const shader = gl.createShader(type)!;
      gl.shaderSource(shader, source);
      gl.compileShader(shader);
      if (!gl.getShaderParameter(shader, gl.COMPILE_STATUS) && !gl.isContextLost()) throw new Error(gl.getShaderInfoLog(shader) ?? '');
      gl.attachShader(program, shader);
    }
    gl.linkProgram(program);
    if (!gl.getProgramParameter(program, gl.LINK_STATUS) && !gl.isContextLost()) throw new Error(gl.getProgramInfoLog(program) ?? '');
    u = Object.fromEntries(['turn', 'move', 'eye', 'lens', 'coding', 'size'].map((name) => [name, gl.getUniformLocation(program, name)]));
    const which = gl.getAttribLocation(program, 'which'), corner = gl.getAttribLocation(program, 'corner');
    gl.bindVertexArray(gl.createVertexArray());
    gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer());
    gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-3, -3, 3, -3, -3, 3, 3, 3]), gl.STATIC_DRAW);
    gl.enableVertexAttribArray(corner);
    gl.vertexAttribPointer(corner, 2, gl.FLOAT, false, 0, 0);
    gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer());  // 그리는 차례: 이 뒤로 늘 물려 있다
    gl.enableVertexAttribArray(which);
    gl.vertexAttribIPointer(which, 1, gl.UNSIGNED_INT, 0, 0);
    gl.vertexAttribDivisor(which, 1);
    gl.useProgram(program);
    gl.enable(gl.BLEND);
    gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
    gl.clearColor(0, 0, 0, 0);
  };
  const upload = (data: PackedSplats) => {
    const texels = data.words.length / 4, height = Math.max(1, Math.ceil(texels / WIDTH)), whole = Math.floor(texels / WIDTH), left = texels - whole * WIDTH;
    if (height > gl.getParameter(gl.MAX_TEXTURE_SIZE)) throw new Error('too many splats: ' + data.count);
    gl.deleteTexture(texture);
    gl.bindTexture(gl.TEXTURE_2D, (texture = gl.createTexture()));
    for (const name of [gl.TEXTURE_MIN_FILTER, gl.TEXTURE_MAG_FILTER]) gl.texParameteri(gl.TEXTURE_2D, name, gl.NEAREST);
    gl.texStorage2D(gl.TEXTURE_2D, 1, gl.RGBA32UI, WIDTH, height);
    if (whole) gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, 0, WIDTH, whole, gl.RGBA_INTEGER, gl.UNSIGNED_INT, data.words);
    if (left) gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, whole, left, 1, gl.RGBA_INTEGER, gl.UNSIGNED_INT, data.words, whole * WIDTH * 4);
    gl.bufferData(gl.ARRAY_BUFFER, data.count * 4, gl.DYNAMIC_DRAW);
    shown = 0;
    asked = '';
  };
  start();
  canvas.addEventListener('webglcontextlost', (event) => event.preventDefault());
  canvas.addEventListener('webglcontextrestored', () => { start(); if (data) upload(data); redraw(); });

  const sorted = ({ room, used, ms }: Sorted) => {
    busy = false;
    spare = room;
    sortMs = ms;
    if (!gl.isContextLost()) {
      gl.bufferSubData(gl.ARRAY_BUFFER, 0, room, 0, used);
      shown = used;
    }
    redraw();
    sort();
  };
  const sort = () => {  // 도는 동안 온 자세는 마지막 것만
    if (busy || !wanted || !data) return;
    const row = wanted, room = spare ?? new Uint32Array(data.count);
    wanted = spare = null;
    busy = true;
    if (worker) return worker.postMessage({ row, room }, [room.buffer]);
    const from = performance.now(), used = sortSplats(xyz, row, room), ms = performance.now() - from;
    queueMicrotask(() => sorted({ room, used, ms }));
  };
  return {
    set(packed: PackedSplats) {
      worker?.terminate();
      worker = spare = wanted = null;
      busy = false;
      data = packed;
      const stride = strideOf(data.degree), floats = new Float32Array(data.words.buffer, data.words.byteOffset, data.words.length);
      xyz = new Float32Array(data.count * 3);
      for (let i = 0; i < data.count; ++i) for (let k = 0; k < 3; ++k) xyz[i * 3 + k] = floats[i * stride + k];
      upload(data);
      try {
        const code = 'const sort=' + sortSplats + ';let xyz;onmessage=({data})=>{if(data.xyz){xyz=data.xyz;return;}const from=performance.now(),used=sort(xyz,data.row,data.room);postMessage({room:data.room,used,ms:performance.now()-from},[data.room.buffer]);};';
        const url = URL.createObjectURL(new Blob([code], { type: 'text/javascript' })), made = new Worker(url);
        made.onmessage = (event: MessageEvent<Sorted>) => { if (worker === made) sorted(event.data); };
        made.onerror = () => { if (worker === made) { worker = null; busy = false; asked = ''; redraw(); } };  // Worker 를 막은 곳: 이 스레드에서
        made.postMessage({ xyz });
        worker = made;
      } catch { worker = null; }
    },
    // 지금 그린 차례가 이 자세의 것이면 true
    draw({ rotation: r, translation: t, fx, fy, cx, cy }: Pose): boolean {
      if (!data || gl.isContextLost()) return false;
      const row: DepthRow = [r[6], r[7], r[8], t[2]];
      if (row.join() !== asked) { asked = row.join(); wanted = row; sort(); }
      gl.viewport(0, 0, canvas.width, canvas.height);
      gl.clear(gl.COLOR_BUFFER_BIT);
      gl.uniformMatrix3fv(u.turn, true, r);
      gl.uniform3f(u.move, t[0], t[1], t[2]);
      gl.uniform3fv(u.eye, [0, 1, 2].map((k) => -(r[k] * t[0] + r[3 + k] * t[1] + r[6 + k] * t[2])));
      gl.uniform4f(u.lens, fx, fy, cx, cy);
      gl.uniform4f(u.coding, data.scaleHigh, data.restMost, strideOf(data.degree) / 4, restOf(data.degree));
      gl.uniform2f(u.size, canvas.width, canvas.height);
      gl.drawArraysInstanced(gl.TRIANGLE_STRIP, 0, 4, shown);
      return !busy && !wanted;
    },
    free() { worker?.terminate(); worker = data = null; gl.getExtension('WEBGL_lose_context')?.loseContext(); },
    get stats() { return { count: data?.count ?? 0, shown, sortMs, worker: !!worker }; },
  };
}

// PointCloud2 → packSplats 에 넣을 배열들. 칸은 이름으로 찾는다. 스플랫이 아니면 던진다
export function decodeSplats(cloud: CloudMessage): SplatArrays {
  const { fields, point_step: step } = cloud, count = cloud.width * cloud.height, end = count * step;
  if (cloud.is_bigendian || cloud.data.length < end) throw new Error('splats: unexpected layout');
  const at = (name: string) => { const field = fields.find((f) => f.name === name && f.datatype === 7); if (!field) throw new Error('splats: missing field ' + name); return field.offset; };
  const rest = fields.filter((f) => f.name.startsWith('f_rest_')).length, degree = Math.sqrt(rest / 3 + 1) - 1;
  if (![0, 1, 2, 3].includes(degree)) throw new Error('splats: unexpected number of color coefficients: ' + rest);
  const names = (name: string, n: number) => Array.from({ length: n }, (_, k) => at(name + k));
  const columns = { positions: ['x', 'y', 'z'].map(at), scales: names('scale_', 3), rotations: names('rot_', 4), opacities: [at('opacity')], harmonics: [...names('f_dc_', 3), ...names('f_rest_', rest)] };
  const view = new DataView(cloud.data.buffer, cloud.data.byteOffset, cloud.data.byteLength);
  const read = (offsets: number[]) => {
    const values = new Float32Array(count * offsets.length);
    let i = 0;
    for (let row = 0; row < end; row += step) for (const offset of offsets) values[i++] = view.getFloat32(row + offset, true);
    return values;
  };
  return { degree, positions: read(columns.positions), scales: read(columns.scales), rotations: read(columns.rotations), opacities: read(columns.opacities), harmonics: read(columns.harmonics) };
}

export class SplatCloud {
  view: SplatView | null = null;
  canvas: HTMLCanvasElement | null = null;
  coming: CloudMessage | null = null;
  count = 0;
  drawn = '';
  pose = '';
  frame = '';
  failed = false;
  empty = false;
  wrong = '';
  clear() {
    this.view?.free();
    Object.assign(this, { view: null, canvas: null, coming: null, count: 0, drawn: '', pose: '', frame: '', failed: false, empty: false, wrong: '' });
  }
  apply(cloud: CloudMessage) {
    if (!(cloud.width * cloud.height)) { this.clear(); this.empty = true; return; }  // 스플랫이 없는 지도
    Object.assign(this, { coming: cloud, empty: false, wrong: '' });
  }
  // 온 것을 (처음 그릴 때) 그릴 것으로 바꾼다. → 그릴 것이 있나
  ready(): boolean {
    if (this.coming && !this.failed) {
      const cloud = this.coming;
      this.coming = null;
      this.canvas ??= document.createElement('canvas');
      this.view ??= splatView(this.canvas, () => { this.drawn = ''; });
      if (!this.view) return !(this.failed = true);
      this.view.set(packSplats(decodeSplats(cloud)));
      this.count = this.view.stats.count;
      this.frame = cloud.header.frame;
      this.drawn = '';
    }
    return this.count > 0;
  }
}

// 3D 화면의 카메라 (points3d.ts 의 PROJECT) 를 draw 의 말로. ratio = 캔버스 화소 / CSS px
export function orbitPose({ yaw, pitch, distance, tx, ty, tz = 0 }: Camera, width: number, height: number, ratio: number, frame: Frame = {}): Pose {
  const cy = Math.cos(yaw), sy = Math.sin(yaw), cp = Math.cos(pitch), sp = Math.sin(pitch), c = Math.cos(frame.yaw || 0), s = Math.sin(frame.yaw || 0), k = Math.min(width, height) * 0.95 * ratio;
  const rows = [[cy, sy, 0], [sy * cp, -cy * cp, -sp], [-sy * sp, cy * sp, -cp]], from = [(frame.x || 0) - tx, (frame.y || 0) - ty, (frame.z || 0) - tz];
  return {
    rotation: rows.flatMap(([a, b, e]) => [a * c + b * s, b * c - a * s, e]),
    translation: rows.map((row, i) => row[0] * from[0] + row[1] * from[1] + row[2] * from[2] + (i === 2 ? distance : 0)),
    fx: k, fy: k, cx: width * ratio / 2 - 0.5, cy: height * ratio * 0.56 - 0.5,
  };
}

// ready 가 true 를 준 것을 그린다
export function drawSplats(context2d: CanvasRenderingContext2D, cloud: SplatCloud, { camera, width, height }: View3d, { frame }: { frame?: Frame } = {}) {
  if (!cloud.canvas || !cloud.view) return;
  const pose = JSON.stringify([camera.yaw, camera.pitch, camera.distance, camera.tx, camera.ty, camera.tz, width, height, frame]), still = pose === cloud.pose;
  cloud.pose = pose;
  // 움직이는 동안은 화면 배율을 1 까지만 (휴대폰 · 고밀도 화면), 멈추면 다 그린다. 바뀐 것이 없으면 앞 그림을 다시 쓴다
  const full = window.devicePixelRatio || 1, ratio = still ? full : Math.min(full, 1), key = pose + ratio;
  if (key !== cloud.drawn) {
    const w = Math.max(1, Math.floor(width * ratio)), h = Math.max(1, Math.floor(height * ratio));
    if (cloud.canvas.width !== w || cloud.canvas.height !== h) Object.assign(cloud.canvas, { width: w, height: h });
    cloud.drawn = key;
    cloud.view.draw(orbitPose(camera, width, height, ratio, frame));
  }
  context2d.drawImage(cloud.canvas, 0, 0, width, height);
}
