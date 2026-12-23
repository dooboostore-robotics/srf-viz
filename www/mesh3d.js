// 3D 지도의 메시 (nvblox_msgs/Mesh 모양 — 바뀐 블록만 온다) 를 그래픽카드 (WebGL) 로 그린다. 3D 화면과 자기 캔버스 · 카메라를 가진 플러그인 탭이 같이 쓴다. 투영은 points3d.js 와 같다.
//   const mesh = new BlockMesh(); mesh.apply(온 메시지); mesh.clear();
//   drawMesh(context2d, mesh, info, look) → false (WebGL 이 없다 — 부른 쪽이 점으로 그린다) | true
//     info: { camera: { yaw, pitch, distance, tx, ty, tz }, width, height (CSS px) } — drawPoints 와 같다
//     look: { frame: {x, y, z, yaw} (없으면 0), live, loaded (지금 쌓은 면 · 불러온 면), — 기본 true, loadedFilled (불러온 지도의 채운 조각을 지름 몇 m 까지 — 기본 Infinity) }
// 규칙은 C++ core/block_mesh.cpp (Qt) 와 같다: 블록을 2 m 쯤의 덩이로 묶어 GPU 버퍼 하나에 두고, 블록이 바뀌면 그 덩이만 다시 올린다. 양면을 다 그리고 (채운 면은 앞만. 보는 쪽으로 법선을 뒤집어) 약한 방향 빛을 준다.
import { PROJECT } from './points3d.js';

const CHUNK_METERS = 2;
const UNSIZED = 102;  // 불러온 채운 면의 a (0.4): 지름을 모르거나 10 m 가 넘는다
const STRIDE = 20;  // 자리 f32 × 3 · 법선 i8 × 4 · 색 u8 × 4

const VERTEX = `
attribute vec3 position;
attribute vec3 normal;
attribute vec4 color;   // a = 종류: 지금 본 1.0 · 불러온 0.9 · 지금 채운 0.5 · 불러온 지도의 채운 0.4 아래 (구멍의 지름: holeAlpha)
${PROJECT}
uniform vec3 eye;
uniform vec3 show;      // 지금 쌓은 면 · 불러온 면 (0 숨김) · 불러온 채운 면은 a 가 이것까지
varying vec3 normal_, view_;
varying float shown, filled;
void main() {
  gl_Position = project(position);
  filled = color.a < 0.7 ? 1.0 : 0.0;
  tint = vec4(color.rgb, 1.0);
  shown = color.a < 0.45 ? (color.a < show.z + 0.002 ? show.y : 0.0) : color.a >= 0.7 && color.a < 0.95 ? show.y : show.x;
  normal_ = normal;
  view_ = eye - position;
}`;
const FRAGMENT = `
precision highp float;
varying vec4 tint;
varying vec3 normal_, view_;
varying float shown, filled;
void main() {
  if (shown < 0.5 || (filled > 0.5 && !gl_FrontFacing)) discard;  // 채운 면 (본 적 없다) 은 앞만: 뒤에서 보면 뚜껑 · 바깥 껍데기가 방 안을 가린다
  float side = dot(normal_, view_) < 0.0 ? -1.0 : 1.0;
  gl_FragColor = vec4(tint.rgb * (0.80 + 0.20 * side * dot(normal_, vec3(0.35, 0.25, 0.90))), 1.0);
}`;

// nvblox_msgs/Mesh (kind 24) 를 푼다 — 배치는 srf-engine src/net/topic_codec.cpp 의 Mesh 와 같다: 머리 · 블록마다의 줄 · 모든 블록의 값을 바이트 자리마다 모은 것.
//   → { header, seq, blockSize (m), clear, blocks: [블록] }. 모양이 맞지 않으면 던진다
export function decodeMesh(reader) {
  const header = { stamp: reader.f64(), frame: reader.str() }, seq = reader.u32(), blockSize = reader.f32(), clear = reader.u8() !== 0, wide = reader.u8() === 4;
  const count = reader.u32();
  if (count * 45 > reader.remaining()) throw new RangeError('mesh: 블록 수가 본문보다 많다');
  const heads = [];
  let vertices = 0, normals = 0, colors = 0, indices = 0;
  for (let b = 0; b < count; ++b) {
    const index = [reader.u32() | 0, reader.u32() | 0, reader.u32() | 0], n = reader.u32(), t = reader.u32() * 3, has = reader.u8();
    heads.push({ index, n, t, has, low: [reader.f32(), reader.f32(), reader.f32()], size: [reader.f32(), reader.f32(), reader.f32()] });
    vertices += n;
    indices += t;
    if (has & 1) normals += n;
    if (has & 2) colors += n;
  }
  if (vertices * 6 + normals * 3 + colors * 4 + indices * (wide ? 4 : 2) !== reader.remaining()) throw new RangeError('mesh: 본문 길이가 맞지 않는다');
  const p = reader.bytes(vertices * 6), q = reader.bytes(normals * 3), c = reader.bytes(colors * 4), s = reader.bytes(indices * (wide ? 4 : 2));
  let v = 0, nv = 0, cv = 0, iv = 0;
  const blocks = heads.map(({ index, n, t, has, low, size }) => {
    const position = new Float32Array(n * 3), color = new Uint8Array(n * 4), triangles = new Uint32Array(t);
    for (let axis = 0; axis < 3; ++axis) {
      const at = axis * 2 * vertices + v, scale = size[axis] / 65535;
      for (let i = 0; i < n; ++i) position[i * 3 + axis] = low[axis] + (p[at + i] | p[at + vertices + i] << 8) * scale;
    }
    v += n;
    let normal = null;
    if (has & 1) {
      normal = new Int8Array(n * 4);
      for (let i = 0; i < n; ++i) for (let k = 0; k < 3; ++k) normal[i * 4 + k] = q[k * normals + nv + i];
      nv += n;
    }
    if (has & 2) {
      for (let i = 0; i < n; ++i) for (let k = 0; k < 4; ++k) color[i * 4 + k] = c[k * colors + cv + i];
      cv += n;
    } else for (let i = 0; i < n; ++i) color.set([180, 180, 180, 255], i * 4);  // 색이 없다: 점과 같은 회색
    for (let i = 0, last = 0; i < t; ++i, ++iv) {  // 앞 번호와의 차
      const step = wide ? (s[iv] | s[indices + iv] << 8 | s[2 * indices + iv] << 16 | s[3 * indices + iv] << 24) : s[iv] | s[indices + iv] << 8;
      last = wide ? (last + step) >>> 0 : (last + step) & 0xffff;
      triangles[i] = last;
    }
    return { index, position, normal: normal ?? normalsOf(position, triangles), color, triangles };
  });
  return { header, seq, blockSize, clear, blocks };
}

// 꼭짓점 법선 = 닿은 삼각형들의 법선 (넓이만큼) 의 평균
function normalsOf(position, triangles) {
  const sum = new Float32Array(position.length), normal = new Int8Array(position.length / 3 * 4);
  for (let t = 0; t + 2 < triangles.length; t += 3) {
    const [a, b, c] = [triangles[t] * 3, triangles[t + 1] * 3, triangles[t + 2] * 3];
    for (let k = 0; k < 3; ++k) {
      const i = (k + 1) % 3, j = (k + 2) % 3;
      const area = (position[b + i] - position[a + i]) * (position[c + j] - position[a + j]) - (position[b + j] - position[a + j]) * (position[c + i] - position[a + i]);
      sum[a + k] += area; sum[b + k] += area; sum[c + k] += area;
    }
  }
  for (let i = 0; i < position.length; i += 3) {
    const length = Math.hypot(sum[i], sum[i + 1], sum[i + 2]) || 1;
    for (let k = 0; k < 3; ++k) normal[i / 3 * 4 + k] = Math.round(sum[i + k] / length * 127);
  }
  return normal;
}

// 불러온 채운 면의 a = 그 조각의 지름 (srf-engine nvblox_msgs.cpp hole_alpha 와 같다): 1 cm – 10 m 를 100 단계 (한 단계 7 %) 로. 지름 d 까지 그릴 때의 a
export function holeAlpha(d) {
  if (!(d > 0)) return -1;
  return (d >= 10 ? UNSIZED : Math.max(1, 2 + Math.floor(100 * Math.log10(d / 0.01) / 3 + 1e-6))) / 255;
}

// 블록: { index: [x, y, z], position: Float32Array (m), normal: Int8Array (꼭짓점마다 4, 127 = 1), color: Uint8Array (r g b a — a 는 면의 종류), triangles: Uint32Array }
export class BlockMesh {
  // filled: 채운 삼각형의 수, sizes: 불러온 채운 면에 지름이 적혀 있다
  constructor() { this.chunks = new Map(); this.triangles = this.filled = 0; this.sizes = false; this.seq = 0; }  // chunks: "x,y,z" → { blocks, dirty, vertices · indices (GPU), count }

  clear() {
    for (const chunk of this.chunks.values()) renderer?.free(chunk);
    this.chunks.clear();
    this.triangles = this.filled = 0;
    this.sizes = false;
  }

  // 온 메시지 (decodeMesh) 하나를 넣는다 (clear 면 다 버리고 받는다). 메시지가 빠졌으면 (seq 가 건너뛰었다) false — 전체를 다시 달라고 해야 한다
  apply(message) {
    const whole = message.clear || message.seq === 0 || message.seq === this.seq + 1;
    if (message.clear) this.clear();
    this.seq = message.seq;
    for (const block of message.blocks) this.setBlock(block, message.blockSize);
    return whole;
  }

  // 온 블록은 그 번호의 옛 블록을 통째로 바꾼다. 꼭짓점이 없으면 지운다
  setBlock(block, blockSize) {
    const per = Math.max(1, Math.round(CHUNK_METERS / Math.max(blockSize, 1e-3)));
    const key = block.index.map((i) => Math.floor(i / per)).join(), id = block.index.join();
    let chunk = this.chunks.get(key);
    if (!chunk) this.chunks.set(key, (chunk = { blocks: new Map(), count: 0 }));
    this.triangles -= (chunk.blocks.get(id)?.triangles.length ?? 0) / 3;
    this.filled -= chunk.blocks.get(id)?.filled ?? 0;
    chunk.blocks.delete(id);
    const vertices = block.position.length / 3;
    if (vertices && block.triangles.length && block.triangles.length % 3 === 0 && block.triangles.every((i) => i < vertices)) {  // 남이 준 번호다
      chunk.blocks.set(id, block);
      this.triangles += block.triangles.length / 3;
      block.filled = 0;
      for (let i = 0; i < block.triangles.length; i += 3) {
        const a = block.color[block.triangles[i] * 4 + 3];
        if (a < 178) ++block.filled;
        if (a < UNSIZED) this.sizes = true;
      }
      this.filled += block.filled;
    }
    chunk.dirty = true;
    if (!chunk.blocks.size) { renderer?.free(chunk); this.chunks.delete(key); }
  }

  bounds() {
    const low = [Infinity, Infinity, Infinity], high = [-Infinity, -Infinity, -Infinity];
    for (const chunk of this.chunks.values())
      for (const { position } of chunk.blocks.values())
        for (let i = 0; i < position.length; ++i) { const a = i % 3, v = position[i]; if (v < low[a]) low[a] = v; if (v > high[a]) high[a] = v; }
    return low[0] <= high[0] ? { low, high } : null;
  }
}

function createRenderer() {
  const canvas = document.createElement('canvas');
  const gl = canvas.getContext('webgl', { alpha: true, premultipliedAlpha: true, antialias: true, depth: true });
  if (!gl) return null;
  let era = 0, program, at, u;  // era: 컨텍스트를 잃었다 되찾을 때마다 는다 — 그 앞의 버퍼는 없는 것이다
  const start = () => {
    if (!gl.getExtension('OES_element_index_uint')) throw new Error('OES_element_index_uint 이 없다');  // 되찾은 컨텍스트에서도 다시 켠다
    program = gl.createProgram();
    for (const [type, source] of [[gl.VERTEX_SHADER, VERTEX], [gl.FRAGMENT_SHADER, FRAGMENT]]) {
      const shader = gl.createShader(type);
      gl.shaderSource(shader, source);
      gl.compileShader(shader);
      if (!gl.getShaderParameter(shader, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(shader));
      gl.attachShader(program, shader);
    }
    gl.linkProgram(program);
    if (!gl.getProgramParameter(program, gl.LINK_STATUS)) throw new Error(gl.getProgramInfoLog(program));
    at = Object.fromEntries(['position', 'normal', 'color'].map((name) => [name, gl.getAttribLocation(program, name)]));
    u = Object.fromEntries(['frame', 'camera', 'lens', 'eye', 'show'].map((name) => [name, gl.getUniformLocation(program, name)]));
    ++era;
  };
  try { start(); } catch (error) {
    console.warn('3D 메시: WebGL 셰이더를 못 만들었다', error);
    return null;
  }
  canvas.addEventListener('webglcontextlost', (event) => event.preventDefault());
  canvas.addEventListener('webglcontextrestored', start);

  const upload = (chunk) => {
    let vertices = 0, indices = 0;
    for (const block of chunk.blocks.values()) { vertices += block.position.length / 3; indices += block.triangles.length; }
    const bytes = new ArrayBuffer(vertices * STRIDE), floats = new Float32Array(bytes), octets = new Uint8Array(bytes), signed = new Int8Array(bytes), index = new Uint32Array(indices);
    let v = 0, t = 0;
    for (const { position, normal, color, triangles } of chunk.blocks.values()) {
      const first = v;
      for (let i = 0; i < position.length / 3; ++i, ++v) {
        const f = v * STRIDE / 4, b = v * STRIDE;
        floats[f] = position[i * 3]; floats[f + 1] = position[i * 3 + 1]; floats[f + 2] = position[i * 3 + 2];
        for (let k = 0; k < 3; ++k) signed[b + 12 + k] = normal[i * 4 + k];
        for (let k = 0; k < 4; ++k) octets[b + 16 + k] = color[i * 4 + k];
      }
      for (const i of triangles) index[t++] = first + i;
    }
    if (chunk.era !== era) { chunk.vertices = gl.createBuffer(); chunk.indices = gl.createBuffer(); chunk.era = era; }
    gl.bindBuffer(gl.ARRAY_BUFFER, chunk.vertices);
    gl.bufferData(gl.ARRAY_BUFFER, bytes, gl.DYNAMIC_DRAW);
    gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, chunk.indices);
    gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, index, gl.DYNAMIC_DRAW);
    chunk.count = indices;
    chunk.dirty = false;
  };

  return {
    free(chunk) {
      if (chunk.era !== era) return;
      gl.deleteBuffer(chunk.vertices);
      gl.deleteBuffer(chunk.indices);
    },
    draw(context2d, mesh, { camera, width, height }, look) {
      if (gl.isContextLost()) return false;
      const ratio = window.devicePixelRatio || 1;
      const w = Math.max(1, Math.floor(width * ratio)), h = Math.max(1, Math.floor(height * ratio));
      if (canvas.width !== w || canvas.height !== h) { canvas.width = w; canvas.height = h; }
      gl.viewport(0, 0, w, h);
      gl.clearColor(0, 0, 0, 0);
      gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
      gl.enable(gl.DEPTH_TEST);
      gl.useProgram(program);
      const f = look.frame || {}, fyaw = f.yaw || 0, sy = Math.sin(camera.yaw), cy = Math.cos(camera.yaw), sp = Math.sin(camera.pitch), cp = Math.cos(camera.pitch);
      gl.uniform4f(u.frame, f.x || 0, f.y || 0, fyaw, (f.z || 0) - (camera.tz || 0));
      gl.uniform4f(u.camera, camera.tx, camera.ty, camera.yaw, camera.pitch);
      gl.uniform4f(u.lens, camera.distance, Math.min(width, height) * 0.95, width, height);
      const ex = camera.tx + sy * sp * camera.distance - (f.x || 0), ey = camera.ty - cy * sp * camera.distance - (f.y || 0);  // 카메라 자리를 메시의 frame 으로
      gl.uniform3f(u.eye, Math.cos(fyaw) * ex + Math.sin(fyaw) * ey, -Math.sin(fyaw) * ex + Math.cos(fyaw) * ey, (camera.tz || 0) + cp * camera.distance - (f.z || 0));
      gl.uniform3f(u.show, look.live === false ? 0 : 1, look.loaded === false ? 0 : 1, holeAlpha(look.loadedFilled ?? Infinity));
      for (const location of Object.values(at)) gl.enableVertexAttribArray(location);
      for (const chunk of mesh.chunks.values()) {
        if (chunk.dirty || chunk.era !== era) upload(chunk);
        gl.bindBuffer(gl.ARRAY_BUFFER, chunk.vertices);
        gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, chunk.indices);
        gl.vertexAttribPointer(at.position, 3, gl.FLOAT, false, STRIDE, 0);
        gl.vertexAttribPointer(at.normal, 3, gl.BYTE, true, STRIDE, 12);
        gl.vertexAttribPointer(at.color, 4, gl.UNSIGNED_BYTE, true, STRIDE, 16);
        gl.drawElements(gl.TRIANGLES, chunk.count, gl.UNSIGNED_INT, 0);
      }
      context2d.drawImage(canvas, 0, 0, width, height);
      return true;
    },
  };
}

let renderer;  // 하나를 같이 쓴다 (브라우저의 WebGL 컨텍스트 수에 한도가 있다)
export function drawMesh(context2d, mesh, info, look = {}) {
  if (renderer === undefined) renderer = createRenderer();
  return renderer ? renderer.draw(context2d, mesh, info, look) : false;
}
