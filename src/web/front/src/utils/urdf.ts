// 로봇의 모양 (robot_description = URDF) 을 관절값 (joint_states) 대로: 링크의 자리, 겉모습, 충돌 도형. 지금 그리는 App 의 것 (state.ts)
import { mat4Apply, mat4Identity, mat4Multiply, mat4RotAxis, mat4Rpy, mat4Translate, type Matrix4 } from '../draw/mat4.ts';
import { meshParser, type MeshPart, rootLink, shapeTriangles, type Triangles, visualColor } from '../draw/urdf_mesh.ts';
import { say, t, type Said, type Tr } from './i18n.ts';
import type { Messages } from './messages.ts';
import { latest } from './state.ts';

type Vector = [number, number, number];
interface Origin { xyz: number[]; rpy: number[] }
type Mesh = { type: 'mesh'; filename: string; scale: number[] };
type Geometry = { type: 'none' } | { type: 'box'; size: number[] } | { type: 'cylinder'; radius: number; length: number } | { type: 'sphere'; radius: number } | Mesh;
/** 링크의 겉모습 · 충돌 도형 하나. triangles: 도형을 한 번 삼각형으로 바꿔 둔 것 */
type Item = { origin: Origin; color: number[]; triangles?: Triangles } & Geometry;
type MeshItem = Item & Mesh;
interface Joint { name: string; type: string; parent: string; child: string; origin: Origin; axis: number[]; lower: number; upper: number; mimic: string | null; multiplier: number }
interface Model { links: Map<string, { collisions: Item[]; visuals: Item[] }>; joints: Joint[] }
interface MeshFile { filename: string; parts: MeshPart[]; error: Said | null }
type Filter = (link: string) => boolean;
export interface Visual { name: string; transform: Matrix4; triangles: Triangles; color?: number[] }
export type Primitive = { name: string } & ({ type: 'box'; corners: number[][] } | { type: 'cylinder'; transform: Matrix4; radius: number; length: number } | { type: 'sphere'; center: number[]; radius: number });

// URDF(turtlebot3_real)의 4축 체인을 joint_states로 순방향 계산한다.
// link1 mount -> joint1(z) -> joint2(y) -> joint3(y) -> joint4(y) -> end.
export function armPoints() {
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
export function urdfJointAxes() {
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

let urdfCache: Model | null = null;
const urdfCaches = new Map<string, Model>();  // URDF 글 → 해석한 것
let urdfSource = '';

function parseUrdfVector(text: string | null | undefined, fallback: number[]) {
  if (!text) return fallback;
  const values = text.trim().split(/\s+/).map(Number);
  return values.length >= fallback.length && values.every(Number.isFinite) ? values : fallback;
}
function parseUrdfOrigin(element: Element): Origin {
  const origin = element.getElementsByTagName('origin')[0];
  return {
    xyz: parseUrdfVector(origin?.getAttribute('xyz'), [0, 0, 0]),
    rpy: parseUrdfVector(origin?.getAttribute('rpy'), [0, 0, 0]),
  };
}
function parseUrdfGeometry(element: Element): Geometry {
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

function urdfModel(): Model | null {
  const text = latest(2, 'robot_description')?.data;
  if (!text) return null;
  if (urdfCache && urdfSource === text) return urdfCache;
  if (urdfCaches.has(text)) return ((urdfSource = text), (urdfCache = urdfCaches.get(text)!));  // 로봇마다 다른 URDF 를 번갈아 그린다
  const document = new DOMParser().parseFromString(text, 'text/xml');
  const clean = (value: string | null | undefined) => String(value || '').replace(/\$\{namespace\}/g, '');
  const materials = new Map<string, number[]>();
  for (const material of document.getElementsByTagName('material')) {  // 이름만 적힌 것은 다른 곳의 같은 이름을 가리킨다
    const rgba = material.getElementsByTagName('color')[0]?.getAttribute('rgba');
    if (rgba) materials.set(clean(material.getAttribute('name')), parseUrdfVector(rgba, [0.7, 0.7, 0.7]).slice(0, 3));
  }
  const links: Model['links'] = new Map();
  for (const link of document.getElementsByTagName('link')) {
    const name = clean(link.getAttribute('name'));
    const collect = (tag: string) => {
      const result: Item[] = [];
      for (const item of link.getElementsByTagName(tag)) {
        const material = item.getElementsByTagName('material')[0];
        result.push({ origin: parseUrdfOrigin(item), color: visualColor(name, materials.get(clean(material?.getAttribute('name')))), ...parseUrdfGeometry(item) });
      }
      return result;
    };
    links.set(name, { collisions: collect('collision'), visuals: collect('visual') });
  }
  const joints: Joint[] = [];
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

export function urdfTransforms(overrides: Map<string, number> | null = null): Map<string, Matrix4> | null {
  const model = urdfModel();
  if (!model) return null;
  const positions = new Map<string, number>();
  if (overrides) {
    for (const [name, value] of overrides) positions.set(name, value);
  } else {
    const message = latest(7, 'joint_states');
    if (message && Array.isArray(message.names) && Array.isArray(message.positions)) {
      for (let i = 0; i < message.names.length && i < message.positions.length; ++i) {
        positions.set(message.names[i], message.positions[i]);
      }
    }
  }
  const byParent = new Map<string, Joint[]>();
  for (const joint of model.joints) {
    if (!joint.parent || !joint.child) continue;
    if (!byParent.has(joint.parent)) byParent.set(joint.parent, []);
    byParent.get(joint.parent)!.push(joint);
  }
  const transforms = new Map<string, Matrix4>();
  const visit = (link: string, transform: Matrix4, depth: number) => {
    if (depth > 64 || transforms.has(link)) return;
    transforms.set(link, transform);
    for (const joint of byParent.get(link) || []) {
      let position = positions.get(joint.name) ?? NaN;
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
  visit(rootLink(model.links.keys(), model.joints), mat4Identity(), 0);
  return transforms;
}

export function urdfLinkFrames() {
  const transforms = urdfTransforms();
  if (!transforms) return [];
  const frames = [];
  for (const [name, transform] of transforms) {
    frames.push({ name, point: mat4Apply(transform, [0, 0, 0]) });
  }
  return frames;
}

// URDF 메시: 파일마다 한 번만 받고 모든 화면이 같이 쓴다. 못 읽은 것은 error 에 까닭을 남기고 화면에 적는다 (noteMeshErrors)
const meshCache = new Map<string, MeshFile>();
let reader: Worker | null = null, reading: Promise<unknown> = Promise.resolve();
// 파일 하나를 Worker 가 푼다, 온 차례대로 하나씩
function readMesh(url: string, buffer: ArrayBuffer, scale: number[]): Promise<MeshPart[]> {
  const turn = reading.catch(() => {}).then(() => new Promise<MeshPart[]>((resolve, reject) => {
    reader ??= new Worker(new URL('./mesh_read.js', import.meta.url), { type: 'module' });
    reader.onmessage = ({ data }: MessageEvent<{ parts?: MeshPart[]; error?: string }>) => (data.parts ? resolve(data.parts) : reject(new Error(data.error)));
    reader.onerror = (event) => { reader = null; reject(new Error(event.message || 'mesh_read.js')); };
    reader.postMessage({ url, buffer, scale }, [buffer]);
  }));
  reading = turn;
  return turn;
}

// package://<패키지>/<경로> → /package/<패키지>/<경로> — 서버가 viz App 의 packages 표 (app.yaml) 로 푼다
function packageMeshUrl(filename: string) {
  const match = /^package:\/\/([^/]+)\/(.+)$/.exec(filename || '');
  return match ? `/package/${match[1]}/${match[2]}` : '';
}

function loadMesh(item: MeshItem) {
  const url = packageMeshUrl(item.filename);
  const key = `${item.filename}|${item.scale.join(',')}`;
  let entry = meshCache.get(key);
  if (!entry) {
    const file: MeshFile = entry = { filename: item.filename, parts: [], error: null };
    meshCache.set(key, file);
    const failed = (error: MeshFile['error']) => { file.error = error; };
    (async () => {
      if (!url) return failed(t('srf-viz.urdf.not_package_package_path'));
      if (!meshParser(url)) return failed('not STL or COLLADA');
      const response = await fetch(url);
      if (!response.ok) return failed(t('srf-viz.urdf.check_that_the_package_is', response.status));
      file.parts = await readMesh(url, await response.arrayBuffer(), item.scale);
    })().catch((error: Error) => failed(error.message)).then(noteMeshErrors);
  }
  return entry;
}

// 못 읽은 메시를 화면 아래에 한 줄로 (누르면 다시 받는다)
function noteMeshErrors() {
  const failed = [...meshCache].filter(([, { error }]) => error);
  const note = document.getElementById('mesh-note')!;
  note.hidden = failed.length === 0;
  if (failed.length === 0) return;
  const lines = (tr: Tr) => failed.map(([, { filename, error }]) => `${filename}: ${tr(error!)}`);
  say(note, t((tr) => tr('srf-viz.urdf.robot_meshes_not_loaded_drawn', failed.length, lines(tr)[0])));
  say(note, t((tr) => lines(tr).join('\n')), 'title');
  note.onclick = () => { for (const [key] of failed) meshCache.delete(key); note.hidden = true; };
}

function urdfItemTransform(linkTransform: Matrix4, item: Item) {
  return mat4Multiply(linkTransform, mat4Multiply(mat4Translate(...item.origin.xyz as Vector), mat4Rpy(...item.origin.rpy as Vector)));
}

// 로봇의 겉모습: visual 마다 메시면 그 메시, 아니면 그 도형 — 모두 삼각형 { name, transform (base_link 기준), triangles }. 2D · 3D · MoveIt 이 이것을 그린다.
//   메시를 아직 못 받았거나 못 읽었으면 그 링크의 충돌 도형 (충돌 메시는 못 읽었을 때만), 그것도 없으면 3 cm 상자.
//   transforms: 링크 → 변환 (기본: 지금 관절값). 거기 있는 링크만 그린다
export function urdfVisuals(transforms = urdfTransforms()) {
  const model = urdfModel();
  if (!model || !transforms) return [];
  const items: Visual[] = [];
  for (const [name, linkTransform] of transforms) {
    const link = model.links.get(name);
    if (!link) continue;
    const add = (item: Item, triangles: Triangles, color: number[] | undefined = item.color) => items.push({ name, transform: urdfItemTransform(linkTransform, item), triangles, color });
    const addShape = (item: Exclude<Item, { type: 'none' }>, color?: number[]) => add(item, item.triangles ??= shapeTriangles(item), color);
    let missing: Item | null = null, broken = false;
    for (const item of link.visuals) {
      if (item.type === 'none') continue;
      if (item.type !== 'mesh') { addShape(item); continue; }
      const { parts, error } = loadMesh(item);
      // 파일이 정한 색이 먼저다. 새까만 것은 조금 띄운다: 0 에는 빛이 안 비쳐 모양이 안 보인다
      for (const { triangles, color } of parts) add(item, triangles, color ? visualColor(name, color).map((value) => Math.max(value, 40)) : item.color);
      if (!parts.length) missing = item, broken ||= error !== null;
    }
    if (!missing) continue;
    const drawn = items.length;
    for (const item of link.collisions) {
      if (item.type === 'none') continue;
      if (item.type !== 'mesh') { addShape(item, missing.color); continue; }
      if (broken) for (const { triangles } of loadMesh(item).parts) add(item, triangles, missing.color);
    }
    if (items.length === drawn) add(missing, shapeTriangles({ type: 'box', size: [0.03, 0.03, 0.03] }));
  }
  return items;
}

// 팔의 다른 자세 (moveit_arm: base → 팔 끝 사슬의 링크 자세들) 로 옮긴 링크 변환 — 지금 자세와 다른 링크만. 사슬에 매달린 링크 (그리퍼 · 손목 카메라) 도 따라간다
export function urdfPosedLinks(path: Messages[9], tip = 'end_effector_link'): Map<string, Matrix4> {
  const model = urdfModel();
  const now = urdfTransforms();
  if (!model || !now) return new Map();
  const chain: string[] = [];
  for (let joint = model.joints.find((item) => item.child === tip); joint; joint = model.joints.find((item) => item.child === joint.parent)) {
    chain.unshift(joint.child);
    if (joint.parent === path.header.frame) break;
  }
  const posed = new Map<string, Matrix4>();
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
    const m = now.get(joint.parent)!;  // 부모 → 이 링크 (지금 관절값) 를 옮긴 부모에 붙인다
    const inverse = [0, 1, 2].map((r) => [m[0][r], m[1][r], m[2][r], -(m[0][r] * m[0][3] + m[1][r] * m[1][3] + m[2][r] * m[2][3])]);
    posed.set(name, mat4Multiply(posed.get(joint.parent)!, mat4Multiply([...inverse, [0, 0, 0, 1]], transform)));
  }
  for (const [name, transform] of posed) {
    if ([0, 1, 2].every((r) => [0, 1, 2, 3].every((c) => Math.abs(transform[r][c] - now.get(name)![r][c]) < 0.003))) posed.delete(name);
  }
  return posed;
}

// 링크의 mesh visual/collision 을 base_link 기준 변환과 함께 모은다. 로딩 전/실패면 빈 배열.
// joint1 회전축의 base_link 좌표 (URDF 고정 링크 오프셋 포함).
// MoveIt 목표 yaw와 접근 가능 공간 평면을 IK와 같은 기준으로 맞춘다.
export function urdfArmOrigin() {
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

export function urdfWorkspace(pitch: number, q1 = 0, steps = 14) {
  const model = urdfModel();
  if (!model) return [];
  const limits = new Map<string, [number, number]>();
  for (const joint of model.joints) {
    if (!/^joint[1-4]$/.test(joint.name)) continue;
    const lower = Number.isFinite(joint.lower) ? joint.lower : -Math.PI;
    const upper = Number.isFinite(joint.upper) ? joint.upper : Math.PI;
    limits.set(joint.name, [Math.min(lower, upper), Math.max(lower, upper)]);
  }
  if (limits.size < 4) return [];
  const desired = Math.max(-1.5, Math.min(1.5, Number(pitch) || 0));
  const q1Limits = limits.get('joint1')!;
  const q1Value = Math.max(q1Limits[0], Math.min(q1Limits[1], Number(q1) || 0));
  const [q2a, q2b] = limits.get('joint2')!;
  const [q3a, q3b] = limits.get('joint3')!;
  const [q4a, q4b] = limits.get('joint4')!;
  const n = Math.max(8, Math.min(20, steps));
  const points: number[][] = [];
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

export function urdfMeshItems(filter?: Filter | null, useVisual = true) {
  const model = urdfModel();
  const transforms = urdfTransforms();
  if (!model || !transforms) return [];
  const items: Visual[] = [];
  for (const [name, link] of model.links) {
    if (filter && !filter(name)) continue;
    const linkTransform = transforms.get(name);
    if (!linkTransform) continue;
    const source = useVisual ? link.visuals : link.collisions;
    for (const item of source) {
      if (item.type !== 'mesh' || !item.filename) continue;
      const transform = urdfItemTransform(linkTransform, item);
      for (const { triangles } of loadMesh(item).parts) items.push({ name, transform, triangles });
    }
  }
  return items;
}

export function urdfPrimitives(filter?: Filter | null, useVisual = false) {
  const model = urdfModel();
  const transforms = urdfTransforms();
  if (!model || !transforms) return [];
  const primitives: Primitive[] = [];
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
        const corners: number[][] = [];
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

export function urdfBoxes(filter?: Filter | null) {
  return urdfPrimitives(filter, false).filter((item) => item.type === 'box');
}

export function isArmLink(name: string) {
  return name === 'end_effector_link' || /^link[1-5]$/.test(name) || name.startsWith('gripper');
}
