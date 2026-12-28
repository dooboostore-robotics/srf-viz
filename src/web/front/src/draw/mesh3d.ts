// 3D 지도의 메시 (nvblox_msgs/Mesh 모양 — 바뀐 블록만 온다) 를 그래픽카드 (WebGL) 로 그린다. 3D 화면과 자기 캔버스 · 카메라를 가진 플러그인 탭이 같이 쓴다. 투영은 points3d.ts 와 같다.
//   const mesh = new BlockMesh(); mesh.apply(온 메시지); mesh.clear();
//   drawMesh(context2d, mesh, info, look) → false (WebGL 이 없다 — 부른 쪽이 점으로 그린다) | true
//     info: { camera: { yaw, pitch, distance, tx, ty, tz }, width, height (CSS px) } — drawPoints 와 같다
//     look: { frame: {x, y, z, yaw} (없으면 0), live, loaded (지금 쌓은 면 · 불러온 면), — 기본 true }
//   mesh.fill(지름 m) → 남은 구멍을 그만큼 메워 같이 그린다 (hole_fill.ts 를 Worker 로. 0 = 온 그대로)
// drawParts(context2d, [{ transform: 4×4, triangles, color }], info, { frame, color: [r, g, b] (주면 모두 이 색), alpha }) → 위와 같은 true | false — 로봇 메시 (host.urdfVisuals). 버퍼는 triangles 배열마다 한 번, 자세만 옮긴다
// 규칙은 C++ core/block_mesh.cpp (Qt) 와 같다: 블록을 2 m 쯤의 덩이로 묶어 GPU 버퍼 하나에 두고, 블록이 바뀌면 그 덩이만 다시 올린다. 양면을 다 그리고 (채운 면은 앞만. 보는 쪽으로 법선을 뒤집어) 약한 방향 빛을 준다.
import type { Patch } from './hole_fill.ts';
import { PROJECT, shaderProgram, type Frame, type View3d } from './points3d.ts';
import type { Triangles } from './urdf_mesh.ts';

export interface Block { index: number[]; position: Float32Array; normal: Int8Array; color: Uint8Array; triangles: Uint32Array }
type Surface = Omit<Block, 'index'>;
export interface MeshMessage { header: { stamp: number; frame: string }; seq: number; blockSize: number; clear: boolean; blocks: Block[] }
interface Chunk<B extends Surface = Surface> {
  blocks: Map<string, B>;
  dirty?: boolean;
  era?: number;             // 아래의 GPU 버퍼를 만든 때
  vertices?: WebGLBuffer;
  indices?: WebGLBuffer;
  count: number;
}
// 그릴 것: 덩이들, 덩이마다의 자세 · 한 색 (로봇 부품)
interface Drawing { chunks: Map<string | number, Chunk>; poses?: Map<Chunk, number[]>; paints?: Map<Chunk, readonly number[]> }
export interface Look { frame?: Frame | null; live?: boolean; loaded?: boolean; alpha?: number }
export interface Part { transform: readonly (readonly number[])[]; triangles: Triangles; color?: readonly number[] | null }
export interface Reader { u8(): number; u32(): number; f32(): number; f64(): number; str(): string; bytes(length: number): Uint8Array; remaining(): number }

const CHUNK_METERS = 2;
const QUIET_MS = 1000;  // 면이 여러 장으로 나뉘어 온다: 이만큼 조용하면 다 온 것으로 보고 구멍을 찾는다
const STRIDE = 20;  // 자리 f32 × 3 · 법선 i8 × 4 · 색 u8 × 4

const VERTEX = `
attribute vec3 position;
attribute vec3 normal;
attribute vec4 color;   // a = 종류: 지금 본 1.0 · 불러온 0.9 · 지금 채운 0.5 · 불러온 지도의 채운 0.4 아래
${PROJECT}
uniform vec3 eye;
uniform vec2 show;      // 지금 쌓은 면 · 불러온 면 (0 숨김)
uniform mat4 model;     // 로봇 부품의 자세 (지도의 면은 그대로)
uniform vec4 paint;     // 로봇 부품의 한 색 (a = 1). a = 0 이면 꼭짓점 색
varying vec3 normal_, view_;
varying float shown, filled;
void main() {
  vec3 at = (model * vec4(position, 1.0)).xyz;
  gl_Position = project(at);
  filled = color.a < 0.7 ? 1.0 : 0.0;
  tint = vec4(mix(color.rgb, paint.rgb, paint.a), 1.0);
  shown = color.a < 0.45 || (color.a >= 0.7 && color.a < 0.95) ? show.y : show.x;
  normal_ = (model * vec4(normal, 0.0)).xyz;
  view_ = eye - at;
}`;
const FRAGMENT = `
precision highp float;
uniform vec4 paint;
varying vec4 tint;
varying vec3 normal_, view_;
varying float shown, filled;
void main() {
  if (shown < 0.5 || (filled > 0.5 && !gl_FrontFacing)) discard;  // 채운 면 (본 적 없다) 은 앞만: 뒤에서 보면 뚜껑 · 바깥 껍데기가 방 안을 가린다
  if (paint.a > 0.5) {  // 부품: 한 색이라 음영이 모양을 보여 준다 (canvas 로 그릴 때와 같은 빛)
    gl_FragColor = vec4(tint.rgb * (0.5 + 0.5 * abs(dot(normalize(normal_), normalize(vec3(0.35, -0.45, 0.82))))), 1.0);
    return;
  }
  float side = dot(normal_, view_) < 0.0 ? -1.0 : 1.0;
  gl_FragColor = vec4(tint.rgb * (0.80 + 0.20 * side * dot(normal_, vec3(0.35, 0.25, 0.90))), 1.0);
}`;

// nvblox_msgs/Mesh (kind 24) 를 푼다 — 배치는 srf-engine src/net/topic_codec.cpp 의 Mesh 와 같다: 머리 · 블록마다의 줄 · 모든 블록의 값을 바이트 자리마다 모은 것.
//   → { header, seq, blockSize (m), clear, blocks: [블록] }. 모양이 맞지 않으면 던진다
export function decodeMesh(reader: Reader): MeshMessage {
  const header = { stamp: reader.f64(), frame: reader.str() }, seq = reader.u32(), blockSize = reader.f32(), clear = reader.u8() !== 0, wide = reader.u8() === 4;
  const count = reader.u32();
  if (count * 45 > reader.remaining()) throw new RangeError('mesh: more blocks than the body holds');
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
  if (vertices * 6 + normals * 3 + colors * 4 + indices * (wide ? 4 : 2) !== reader.remaining()) throw new RangeError('mesh: wrong body length');
  const p = reader.bytes(vertices * 6), q = reader.bytes(normals * 3), c = reader.bytes(colors * 4), s = reader.bytes(indices * (wide ? 4 : 2));
  let v = 0, nv = 0, cv = 0, iv = 0;
  const blocks = heads.map(({ index, n, t, has, low, size }) => {
    const position = new Float32Array(n * 3), color = new Uint8Array(n * 4), triangles = new Uint32Array(t);
    for (let axis = 0; axis < 3; ++axis) {
      const at = axis * 2 * vertices + v, scale = size[axis] / 65535;
      for (let i = 0; i < n; ++i) position[i * 3 + axis] = low[axis] + (p[at + i] | p[at + vertices + i] << 8) * scale;
    }
    v += n;
    let normal: Int8Array | null = null;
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
function normalsOf(position: Float32Array, triangles: Uint32Array) {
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

// 블록: { index: [x, y, z], position: Float32Array (m), normal: Int8Array (꼭짓점마다 4, 127 = 1), color: Uint8Array (r g b a — a 는 면의 종류), triangles: Uint32Array }
export class BlockMesh {
  #changed = 0; #filling = ''; #worker: Worker | null = null;
  #waited: MeshMessage[] | null = null;  // waited: get_mesh 의 답을 기다리는 동안 온 것 (null = 안 기다린다)
  // chunks: "x,y,z" → { blocks, dirty, vertices · indices (GPU), count }, 메운 조각은 'holes' 한 덩이. holes: 메운 구멍의 수 (null = 안 메웠거나 메우는 중)
  chunks = new Map<string, Chunk>();
  triangles = 0;
  seq = 0;
  holes: number | null = null;

  clear() {
    for (const chunk of this.chunks.values()) renderer?.free(chunk);
    this.chunks.clear();
    this.triangles = 0;
    this.#touch();
  }

  // 면이 바뀌었다: 메운 조각은 옛 면의 것이다
  #touch() {
    this.#changed = performance.now();
    this.#unfill();
  }
  #unfill() {
    this.#worker?.terminate();
    this.#worker = this.holes = null;
    this.#filling = '';
    const filled = this.chunks.get('holes');
    if (filled) { renderer?.free(filled); this.chunks.delete('holes'); }
  }
  // 남은 구멍 가운데 지름 diameter (m) 까지를 메워 같이 그린다 (0 = 온 그대로). 자주 불러도 된다: 면이나 지름이 바뀐 때만 Worker 에 시킨다
  fill(diameter: number) {
    if (!(diameter > 0) || !this.triangles) { if (this.#filling) this.#unfill(); return; }
    if (this.#filling === String(diameter) || performance.now() - this.#changed < QUIET_MS) return;
    this.#unfill();
    this.#filling = String(diameter);
    const order = (a: Block, b: Block) => a.index[0] - b.index[0] || a.index[1] - b.index[1] || a.index[2] - b.index[2];  // C++ 의 gather 와 같은 차례
    const blocks = [...this.chunks.values()].flatMap((chunk) => [...chunk.blocks.values()] as Block[]).sort(order);
    const count = blocks.reduce((sum, block) => sum + block.position.length / 3, 0), xyz = new Float32Array(count * 3), color = new Uint8Array(count * 4), triangles = new Uint32Array(this.triangles * 3);
    let v = 0, t = 0;
    for (const block of blocks) {
      xyz.set(block.position, v * 3);
      color.set(block.color, v * 4);
      for (const i of block.triangles) triangles[t++] = v + i;
      v += block.position.length / 3;
    }
    const worker = this.#worker = new Worker(new URL('./hole_fill.js', import.meta.url), { type: 'module' });
    worker.onerror = (event) => console.warn('3D mesh: the holes were not filled', event.message);
    worker.onmessage = ({ data }: MessageEvent<Patch>) => {
      worker.terminate();
      if (worker !== this.#worker) return;
      this.#worker = null;
      this.holes = data.holes;
      if (data.triangles.length) this.chunks.set('holes', { blocks: new Map([['holes', data]]), dirty: true, count: 0 });
    };
    worker.postMessage({ xyz, color, triangles, diameter }, [xyz.buffer, color.buffer, triangles.buffer]);
  }

  // 온 메시지 (decodeMesh) 하나를 넣는다 (clear 면 다 버리고 받는다). 메시지가 빠졌으면 (seq 가 건너뛰었다) false — 내는 노드의 get_mesh 를 불러 답을 applyWhole 에 준다.
  //   그 답을 기다리는 동안 온 것은 모아 두었다가 답보다 새 것만 넣는다 (clear 가 오면 그것이 전체이니 기다림이 끝난다)
  apply(message: MeshMessage): boolean {
    if (message.clear) {
      this.clear();
      this.#waited = null;
    } else if (message.seq !== 0) {
      if (this.#waited) { this.#waited.push(message); return true; }
      if (message.seq <= this.seq) return true;  // get_mesh 의 답에 이미 들어 있다
      if (message.seq !== this.seq + 1) { this.#waited = [message]; return false; }
    }
    this.seq = message.seq;
    for (const block of message.blocks) this.setBlock(block, message.blockSize);
    return true;
  }
  // 바뀐 블록만 오는 토픽을 구독한 바로 뒤: 비우고, 곧 부를 get_mesh 의 답을 기다린다
  waitWhole() { this.clear(); this.#waited = []; }
  // get_mesh 의 답. 그 사이의 것도 빠졌으면 false: 다시 부른다
  applyWhole(message: MeshMessage): boolean {
    const waited = this.#waited;
    if (!waited) return true;  // 그 사이 전체 (clear) 가 토픽으로 왔다
    this.apply({ ...message, clear: true });
    return waited.map((one) => this.apply(one)).every(Boolean);
  }

  // 온 블록은 그 번호의 옛 블록을 통째로 바꾼다. 꼭짓점이 없으면 지운다
  setBlock(block: Block, blockSize: number) {
    const per = Math.max(1, Math.round(CHUNK_METERS / Math.max(blockSize, 1e-3)));
    const key = block.index.map((i) => Math.floor(i / per)).join(), id = block.index.join();
    let chunk = this.chunks.get(key);
    if (!chunk) this.chunks.set(key, (chunk = { blocks: new Map(), count: 0 }));
    this.triangles -= (chunk.blocks.get(id)?.triangles.length ?? 0) / 3;
    chunk.blocks.delete(id);
    const vertices = block.position.length / 3;
    if (vertices && block.triangles.length && block.triangles.length % 3 === 0 && block.triangles.every((i) => i < vertices)) {  // 남이 준 번호다
      chunk.blocks.set(id, block);
      this.triangles += block.triangles.length / 3;
    }
    chunk.dirty = true;
    this.#touch();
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

type Renderer = NonNullable<ReturnType<typeof createRenderer>>;
function createRenderer() {
  const canvas = document.createElement('canvas');
  const gl = canvas.getContext('webgl', { alpha: true, premultipliedAlpha: true, antialias: true, depth: true });
  if (!gl) return null;
  let era = 0, program: WebGLProgram, at: Record<'position' | 'normal' | 'color', number>, u: Record<string, WebGLUniformLocation | null>;  // era: 컨텍스트를 잃었다 되찾을 때마다 는다 — 그 앞의 버퍼는 없는 것이다
  const start = () => {
    if (!gl.getExtension('OES_element_index_uint')) throw new Error('no OES_element_index_uint');  // 되찾은 컨텍스트에서도 다시 켠다
    program = shaderProgram(gl, VERTEX, FRAGMENT);
    at = { position: gl.getAttribLocation(program, 'position'), normal: gl.getAttribLocation(program, 'normal'), color: gl.getAttribLocation(program, 'color') };
    u = Object.fromEntries(['frame', 'camera', 'lens', 'eye', 'show', 'model', 'paint'].map((name) => [name, gl.getUniformLocation(program, name)]));
    ++era;
  };
  try { start(); } catch (error) {
    console.warn('3D mesh: no WebGL shader', error);
    return null;
  }
  canvas.addEventListener('webglcontextlost', (event) => event.preventDefault());
  canvas.addEventListener('webglcontextrestored', start);

  const upload = (chunk: Chunk) => {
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
    gl.bindBuffer(gl.ARRAY_BUFFER, chunk.vertices!);
    gl.bufferData(gl.ARRAY_BUFFER, bytes, gl.DYNAMIC_DRAW);
    gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, chunk.indices!);
    gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, index, gl.DYNAMIC_DRAW);
    chunk.count = indices;
    chunk.dirty = false;
  };

  return {
    free(chunk: Chunk) {
      if (chunk.era !== era) return;
      gl.deleteBuffer(chunk.vertices!);
      gl.deleteBuffer(chunk.indices!);
    },
    draw(context2d: CanvasRenderingContext2D, mesh: Drawing, { camera, width, height }: View3d, look: Look): boolean {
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
      gl.uniform2f(u.show, look.live === false ? 0 : 1, look.loaded === false ? 0 : 1);
      for (const location of Object.values(at)) gl.enableVertexAttribArray(location);
      for (const chunk of mesh.chunks.values()) {
        gl.uniformMatrix4fv(u.model, false, mesh.poses?.get(chunk) ?? IDENTITY);
        const color = mesh.paints?.get(chunk), [red, green, blue] = color ?? [0, 0, 0];
        gl.uniform4f(u.paint, red / 255, green / 255, blue / 255, color ? 1 : 0);
        if (chunk.dirty || chunk.era !== era) upload(chunk);
        gl.bindBuffer(gl.ARRAY_BUFFER, chunk.vertices!);
        gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, chunk.indices!);
        gl.vertexAttribPointer(at.position, 3, gl.FLOAT, false, STRIDE, 0);
        gl.vertexAttribPointer(at.normal, 3, gl.BYTE, true, STRIDE, 12);
        gl.vertexAttribPointer(at.color, 4, gl.UNSIGNED_BYTE, true, STRIDE, 16);
        gl.drawElements(gl.TRIANGLES, chunk.count, gl.UNSIGNED_INT, 0);
      }
      context2d.save();
      context2d.globalAlpha *= look.alpha ?? 1;  // 다 그린 그림을 한 번에 비친다: 겹친 부품이 진해지지 않는다
      context2d.drawImage(canvas, 0, 0, width, height);
      context2d.restore();
      return true;
    },
  };
}

const IDENTITY = [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1];
let renderer: Renderer | null | undefined;  // 하나를 같이 쓴다 (브라우저의 WebGL 컨텍스트 수에 한도가 있다)
export function drawMesh(context2d: CanvasRenderingContext2D, mesh: Drawing, info: View3d, look: Look = {}): boolean {
  if (renderer === undefined) renderer = createRenderer();
  return renderer ? renderer.draw(context2d, mesh, info, look) : false;
}

const parts = new WeakMap<Triangles, Chunk>();  // triangles 배열 → 덩이 (GPU 버퍼). 모양은 안 바뀐다
function partChunk(triangles: Triangles): Chunk {
  const known = parts.get(triangles);
  if (known) return known;
  const position = triangles.fine ?? Float32Array.from(triangles.flat(2)), count = position.length / 3, normal = new Int8Array(count * 4);
  if (triangles.normals) for (let i = 0; i < count; ++i) for (let k = 0; k < 3; ++k) normal[i * 4 + k] = Math.round(triangles.normals[i * 3 + k] * 127);
  else for (let i = 0; i < position.length; i += 9) {  // 삼각형마다 한 법선 (꺾인 모서리가 뭉개지지 않는다)
    const [ux, uy, uz, vx, vy, vz] = [3, 4, 5, 6, 7, 8].map((k) => position[i + k] - position[i + k % 3]);
    const n = [uy * vz - uz * vy, uz * vx - ux * vz, ux * vy - uy * vx], length = Math.hypot(...n) || 1;
    for (let corner = 0; corner < 3; ++corner) for (let k = 0; k < 3; ++k) normal[(i / 3 + corner) * 4 + k] = Math.round(n[k] / length * 127);
  }
  const block = { position, normal, color: new Uint8Array(count * 4).fill(255), triangles: Uint32Array.from({ length: count }, (_, i) => i) };
  const chunk: Chunk = { blocks: new Map([['', block]]), dirty: true, count: 0 };
  parts.set(triangles, chunk);
  return chunk;
}
export function drawParts(context2d: CanvasRenderingContext2D, items: Part[], info: View3d, { frame, color, alpha = 1 }: { frame?: Frame | null; color?: readonly number[] | null; alpha?: number } = {}): boolean {
  // 같은 메시를 두 자리에 쓰는 로봇은 (양쪽이 같은 바퀴) 나눠 그린다
  let rest = items;
  while (rest.length) {
    const poses = new Map<Chunk, number[]>(), paints = new Map<Chunk, readonly number[]>(), later: Part[] = [];
    for (const item of rest) {
      const chunk = partChunk(item.triangles), m = item.transform;
      if (poses.has(chunk)) { later.push(item); continue; }
      paints.set(chunk, color ?? item.color ?? [185, 195, 210]);
      poses.set(chunk, [0, 1, 2, 3].flatMap((k) => [m[0][k], m[1][k], m[2][k], k === 3 ? 1 : 0]));
    }
    if (!drawMesh(context2d, { chunks: new Map([...poses.keys()].map((chunk, i) => [i, chunk])), poses, paints }, info, { frame, alpha })) return false;
    rest = later;
  }
  return true;
}
