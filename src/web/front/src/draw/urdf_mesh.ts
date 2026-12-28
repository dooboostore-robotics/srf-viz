// URDF 의 메시 (이진 STL, COLLADA) · 도형 → 삼각형 [[x,y,z] × 3] (m). 2D · 3D · MoveIt 화면이 같은 것을 그린다. DOM 을 안 쓴다 (tests/test_urdf_mesh.mjs).
// Qt 의 qt/robot_model.cpp 와 같은 단순화: 정점을 격자에 붙인다. 12 mm 에서 시작해 삼각형이 kBudget 을 넘기 전까지 잘게 —
//   큰 몸판은 12 mm, 바퀴는 8 mm, 나사 · 브래킷은 3 mm (모두 12 mm 로 하면 작은 부품이 사라진다)
import { mat4Identity, mat4Multiply, mat4RotAxis, mat4Translate, type Matrix4 } from './mat4.ts';

const kBudget = 900;
const kGrids = [0.012, 0.008, 0.006, 0.004, 0.003];
const kFine = 20000;
const kMost = 500000;

export type Point = number[];                                          // [x, y, z]
// [점 셋] 여럿. fine · normals: 그래픽카드가 그릴 것 (꼭짓점마다 3 수 · 줄이기 전 면의 법선)
export type Triangles = Point[][] & { fine?: Float32Array; normals?: Float32Array };
export type Shape = { type: 'box'; size: number[] } | { type: 'cylinder'; radius: number; length: number } | { type: 'sphere'; radius: number } | { type: 'mesh' };

// from 을 주면 남은 삼각형이 원래 어디 것이었는지 적는다
function simplify(vertices: Float32Array, grid: number, from?: number[]): Triangles {
  const points = new Map<number, Point & { index: number }>();
  const seen = new Set<string>();
  const triangles: Triangles = [];
  const corner = (at: number) => {
    const [x, y, z] = [0, 1, 2].map((axis) => Math.round(vertices[at + axis] / grid));
    const key = ((x + 65536) * 131072 + y + 65536) * 131072 + z + 65536;
    let point = points.get(key);
    if (!point) points.set(key, point = Object.assign([x * grid, y * grid, z * grid], { index: points.size }));
    return point;
  };
  for (let at = 0; at < vertices.length; at += 9) {
    const triangle = [corner(at), corner(at + 3), corner(at + 6)];
    const [a, b, c] = triangle.map((point) => point.index);
    if (a === b || b === c || a === c) continue;
    const key = [a, b, c].sort((left, right) => left - right).join();
    if (!seen.has(key)) { seen.add(key); triangles.push(triangle); from?.push(at); }
  }
  return triangles;
}

/** 메시의 한 색짜리 조각. color: 파일이 정한 색 [r, g, b] (0–1), 없으면 null */
export interface MeshPart { triangles: Triangles; color: number[] | null }

// 파일의 이름으로 (주소의 ?v=1 · #… 은 이름이 아니다). 모르는 것이면 null: 큰 파일을 받지 않는다
export function meshParser(url: string): ((buffer: ArrayBuffer, scale: readonly number[]) => MeshPart[]) | null {
  const name = url.split(/[?#]/)[0];
  if (/\.stl$/i.test(name)) return (buffer, scale) => [{ triangles: parseStl(buffer, scale), color: null }];
  if (/\.dae$/i.test(name)) return (buffer, scale) => parseCollada(new TextDecoder().decode(buffer), scale);
  return null;
}

export function parseStl(buffer: ArrayBuffer, scale: readonly number[] = [1, 1, 1]): Triangles {
  const view = new DataView(buffer);
  const count = view.byteLength < 84 ? 0 : view.getUint32(80, true);
  if (count === 0 || count > kMost || 84 + count * 50 > view.byteLength) throw new Error('not a binary STL');
  const vertices = new Float32Array(count * 9);
  for (let i = 0; i < count; ++i) {
    for (let k = 0; k < 9; ++k) vertices[i * 9 + k] = view.getFloat32(84 + i * 50 + 12 + k * 4, true) * scale[k % 3];
  }
  return reduce(vertices);
}

// 꼭짓점 (삼각형마다 9 수, m) → 그릴 것
function reduce(vertices: Float32Array): Triangles {
  const count = vertices.length / 9;
  // fine: 그래픽카드가 그릴 것 (mesh3d.ts drawParts) — 원래 삼각형, 큰 메시는 2 mm 격자로. 돌려주는 성긴 것은 2D 와 WebGL 이 없을 때
  //   법선은 원래 삼각형의 것: 격자에 붙은 면의 것을 쓰면 둥근 면이 자글자글하다
  const from: number[] | undefined = count > kFine ? [] : undefined, fine = from ? Float32Array.from(simplify(vertices, 0.002, from).flat(2)) : vertices, normals = new Float32Array(fine.length);
  for (let i = 0; i < fine.length; i += 9) {  // 삼각형마다 한 법선 (꺾인 모서리가 뭉개지지 않는다)
    const at = from ? from[i / 9] : i;
    const [ux, uy, uz, vx, vy, vz] = [3, 4, 5, 6, 7, 8].map((k) => vertices[at + k] - vertices[at + k % 3]);
    const n = [uy * vz - uz * vy, uz * vx - ux * vz, ux * vy - uy * vx], length = Math.hypot(...n) || 1;
    for (let k = 0; k < 9; ++k) normals[i + k] = n[k % 3] / length;
  }
  const withFine = (triangles: Triangles): Triangles => Object.assign(triangles, { fine, normals });
  if (count <= kBudget) return withFine(Array.from({ length: count }, (_, i) => [0, 3, 6].map((k) => Array.from(vertices.subarray(i * 9 + k, i * 9 + k + 3)))));
  let best = simplify(vertices, kGrids[0]);
  for (const grid of kGrids.slice(1)) {
    const finer = simplify(vertices, grid);
    if (finer.length > kBudget) break;
    best = finer;
  }
  return withFine(best);
}

interface Xml { tag: string; id: string; attributes: Record<string, string>; children: Xml[]; text: string }
function parseXml(text: string): Xml {
  const root: Xml = { tag: '', id: '', attributes: {}, children: [], text: '' }, open = [root];
  const source = text.replace(/<!--.*?-->/gs, '');
  let end = 0;
  for (const match of source.matchAll(/<(\/?)([\w:.-]+)((?:\s+[\w:.-]+\s*=\s*(?:"[^"]*"|'[^']*'))*)\s*(\/?)>/g)) {
    const [all, closing, tag, given, empty] = match, top = open.at(-1)!;
    if (closing) {
      if (top.tag !== tag) throw new Error(`XML: ${top.tag} is not closed`);
      if (!top.children.length) top.text = source.slice(end, match.index);
      open.pop();
    } else {
      const attributes = Object.fromEntries(Array.from(given.matchAll(/([\w:.-]+)\s*=\s*(?:"([^"]*)"|'([^']*)')/g), ([, name, a, b]) => [name, a ?? b]));
      const node: Xml = { tag, id: attributes.id ?? '', attributes, children: [], text: '' };
      top.children.push(node);
      if (!empty) open.push(node);
    }
    end = match.index + all.length;
  }
  if (open.length > 1) throw new Error(`XML: ${open.at(-1)!.tag} is not closed`);
  return root;
}

// COLLADA (.dae): 장면의 노드마다 그 자리로 옮긴 삼각형, 재질의 색 (diffuse) 마다 한 조각. 그림 (texture) · 뼈대 · 빛은 안 읽는다.
//   up_axis 는 안 본다 (RViz 처럼): URDF 의 자리는 파일에 적힌 좌표로 맞춰 놓은 것이다
export function parseCollada(text: string, scale: readonly number[] = [1, 1, 1]): MeshPart[] {
  const root = parseXml(text), ids = new Map<string, Xml>();
  const all = (node: Xml, tag: string): Xml[] => node.children.flatMap((child) => (child.tag === tag ? [child, ...all(child, tag)] : all(child, tag)));
  const kids = (node: Xml | undefined, tag: string) => node?.children.filter((child) => child.tag === tag) ?? [];
  const index = (node: Xml) => { if (node.id) ids.set(node.id, node); node.children.forEach(index); };
  index(root);
  const find = (url = '') => ids.get(url.replace('#', ''));
  const numbers = (node?: Xml) => (node?.text.trim() ? node.text.trim().split(/\s+/).map(Number) : []);
  if (root.children.at(-1)?.tag !== 'COLLADA') throw new Error('not COLLADA');
  const meter = Number(all(root, 'unit')[0]?.attributes.meter ?? 1);

  const pieces = new Map<string, { color: number[] | null; vertices: number[][] }>();  // 색 → 삼각형들
  let count = 0;
  const colorOf = (material?: string) => {
    const effect = find(kids(find(material), 'instance_effect')[0]?.attributes.url);
    const color = effect && numbers(kids(all(effect, 'diffuse')[0], 'color')[0]);
    return color && color.length >= 3 ? color.slice(0, 3) : null;
  };
  const addGeometry = (mesh: Xml, pose: Matrix4, materials: Map<string, string>) => {
    const sources = new Map<string, { values: number[]; stride: number }>();
    const positions = (vertices?: Xml) => {
      const url = kids(vertices, 'input').find((input) => input.attributes.semantic === 'POSITION')?.attributes.source ?? '', source = find(url);
      if (!sources.has(url)) sources.set(url, { values: numbers(kids(source, 'float_array')[0]), stride: Number((source && all(source, 'accessor')[0]?.attributes.stride) ?? 3) });
      return sources.get(url)!;
    };
    for (const face of mesh.children) {
      if (!['triangles', 'polylist', 'polygons'].includes(face.tag)) continue;
      const inputs = kids(face, 'input'), corner = inputs.find((input) => input.attributes.semantic === 'VERTEX');
      if (!corner) continue;
      const step = Math.max(...inputs.map((input) => Number(input.attributes.offset))) + 1, at = Number(corner.attributes.offset);
      const { values, stride } = positions(find(corner.attributes.source));
      const color = colorOf(materials.get(face.attributes.material)), key = String(color);
      if (!pieces.has(key)) pieces.set(key, { color, vertices: [] });
      const { vertices } = pieces.get(key)!, sizes = numbers(kids(face, 'vcount')[0]);
      for (const p of kids(face, 'p').map(numbers)) {
        const corners = p.length / step;
        for (let first = 0, k = 0; first < corners; ++k) {
          const size = face.tag === 'triangles' ? 3 : face.tag === 'polylist' ? sizes[k] : corners;
          if (!(size >= 1) || first + size > corners) throw new Error('COLLADA: the faces are cut');
          for (let i = 2; i < size; ++i) {  // 다각형은 부채꼴로
            if (++count > kMost) throw new Error(`COLLADA: more than ${kMost} triangles`);
            const triangle = [];
            for (const j of [0, i - 1, i]) {
              const v = p[(first + j) * step + at] * stride;
              if (!Number.isFinite(values[v + 2])) throw new Error('COLLADA: a vertex is not there');
              for (const row of [0, 1, 2]) triangle.push((pose[row][0] * values[v] + pose[row][1] * values[v + 1] + pose[row][2] * values[v + 2] + pose[row][3]) * meter * scale[row]);
            }
            vertices.push(triangle);
          }
          first += size;
        }
      }
    }
  };
  const visit = (node: Xml, parent: Matrix4, depth: number) => {
    if (depth > 64) throw new Error('COLLADA: the nodes go round');
    let pose = parent;
    for (const child of node.children) {  // 적힌 차례로 곱한다
      const n = child.tag === 'matrix' || child.tag === 'translate' || child.tag === 'rotate' || child.tag === 'scale' ? numbers(child) : [];
      if (child.tag === 'matrix') pose = mat4Multiply(pose, [n.slice(0, 4), n.slice(4, 8), n.slice(8, 12), n.slice(12, 16)]);
      else if (child.tag === 'translate') pose = mat4Multiply(pose, mat4Translate(n[0], n[1], n[2]));
      else if (child.tag === 'rotate') pose = mat4Multiply(pose, mat4RotAxis(n.slice(0, 3), n[3] * Math.PI / 180));
      else if (child.tag === 'scale') pose = mat4Multiply(pose, [[n[0], 0, 0, 0], [0, n[1], 0, 0], [0, 0, n[2], 0], [0, 0, 0, 1]]);
    }
    for (const child of node.children) {
      if (child.tag === 'node') visit(child, pose, depth + 1);
      const target = child.tag.startsWith('instance_') ? find(child.attributes.url) : undefined;
      if (child.tag === 'instance_node' && target) visit(target, pose, depth + 1);
      const mesh = child.tag === 'instance_geometry' && kids(target, 'mesh')[0];
      if (mesh) addGeometry(mesh, pose, new Map(all(child, 'instance_material').map(({ attributes }) => [attributes.symbol, attributes.target])));
    }
  };
  const scene = find(all(root, 'instance_visual_scene')[0]?.attributes.url) ?? all(root, 'visual_scene')[0];
  if (scene) visit(scene, mat4Identity(), 0);
  if (!count) throw new Error('COLLADA: no triangles');
  return [...pieces.values()].filter(({ vertices }) => vertices.length).map(({ color, vertices }) => {
    const flat = new Float32Array(vertices.length * 9);
    vertices.forEach((triangle, i) => flat.set(triangle, i * 9));
    return { triangles: reduce(flat), color };
  });
}

// 로봇을 그리는 기준 링크: base_link, 없으면 (바닥에 붙은 팔: world …) 어느 관절의 자식도 아닌 링크
export function rootLink(links: Iterable<string>, joints: readonly { child: string }[]): string {
  const names = [...links], children = new Set(joints.map((joint) => joint.child));
  return names.includes('base_link') ? 'base_link' : names.find((name) => !children.has(name)) ?? 'base_link';
}

// 링크의 색 [r, g, b] (0–255): URDF 의 material, 없으면 링크 이름으로. Qt (qt/robot_model.cpp) 와 같은 색 · 같은 밝기 (QColor::lighter 165)
export function visualColor(name: string, material?: readonly number[] | null): number[] {
  const [r, g, b] = (material ?? (/wheel/.test(name) ? [55, 58, 66] : /scan|lidar/.test(name) ? [95, 100, 112] : /camera/.test(name) ? [70, 74, 84]
    : /^base_(footprint|link)$/.test(name) ? [180, 187, 200] : [145, 150, 165]).map((value) => value / 255));
  const top = Math.max(r, g, b), low = Math.min(r, g, b), bright = top * 1.65;
  if (top === 0) return [0, 0, 0];
  const saturation = Math.max(0, (top - low) / top - Math.max(0, bright - 1));  // 넘치는 밝기는 색을 옅게 한다
  return [r, g, b].map((value) => Math.round(255 * Math.min(1, bright) * (1 - (top > low ? saturation * (top - value) / (top - low) : 0))));
}

// 상자 · 원통 · 공
export function shapeTriangles(shape: Shape): Triangles {
  const triangles: Triangles = [];
  const quad = (a: Point, b: Point, c: Point, d: Point) => triangles.push([a, b, c], [a, c, d]);
  if (shape.type === 'box') {
    const [x, y, z] = shape.size.map((value) => Math.max(0.001, value / 2));
    for (const s of [-1, 1]) {
      quad([s * x, -y, -z], [s * x, y, -z], [s * x, y, z], [s * x, -y, z]);
      quad([-x, s * y, -z], [x, s * y, -z], [x, s * y, z], [-x, s * y, z]);
      quad([-x, -y, s * z], [x, -y, s * z], [x, y, s * z], [-x, y, s * z]);
    }
  } else if (shape.type === 'cylinder' || shape.type === 'sphere') {
    // 옆모습 (반지름, 높이) 을 돌린다
    const rings = shape.type === 'cylinder'
      ? [[0, -shape.length / 2], [shape.radius, -shape.length / 2], [shape.radius, shape.length / 2], [0, shape.length / 2]]
      : Array.from({ length: 9 }, (_, i) => [shape.radius * Math.sin(i * Math.PI / 8), -shape.radius * Math.cos(i * Math.PI / 8)]);
    const at = ([radius, z]: number[], i: number) => [radius * Math.cos(i * Math.PI / 8), radius * Math.sin(i * Math.PI / 8), z];
    for (let ring = 1; ring < rings.length; ++ring) {
      for (let i = 0; i < 16; ++i) quad(at(rings[ring - 1], i), at(rings[ring - 1], i + 1), at(rings[ring], i + 1), at(rings[ring], i));
    }
  }
  return triangles;
}
