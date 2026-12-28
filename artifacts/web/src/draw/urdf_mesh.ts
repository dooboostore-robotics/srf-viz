// URDF 의 메시 (이진 STL) · 도형 → 삼각형 [[x,y,z] × 3] (m). 2D · 3D · MoveIt 화면이 같은 것을 그린다. DOM 을 안 쓴다 (tests/test_urdf_mesh.mjs).
// Qt 의 qt/robot_model.cpp 와 같은 단순화: 정점을 격자에 붙인다. 12 mm 에서 시작해 삼각형이 kBudget 을 넘기 전까지 잘게 —
//   큰 몸판은 12 mm, 바퀴는 8 mm, 나사 · 브래킷은 3 mm (모두 12 mm 로 하면 작은 부품이 사라진다)
const kBudget = 900;
const kGrids = [0.012, 0.008, 0.006, 0.004, 0.003];
const kFine = 20000;

export type Point = number[];                                          // [x, y, z]
export type Triangles = Point[][] & { fine?: Float32Array };  // [점 셋] 여럿
export type Shape = { type: 'box'; size: number[] } | { type: 'cylinder'; radius: number; length: number } | { type: 'sphere'; radius: number } | { type: 'mesh' };

function simplify(vertices: Float32Array, grid: number): Triangles {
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
    if (!seen.has(key)) { seen.add(key); triangles.push(triangle); }
  }
  return triangles;
}

// 읽을 수 있는 메시인가: 주소의 ?v=1 · #… 은 이름이 아니다
export const isStl = (url: string) => /\.stl$/i.test(url.split(/[?#]/)[0]);

export function parseStl(buffer: ArrayBuffer, scale: readonly number[] = [1, 1, 1]): Triangles {
  const view = new DataView(buffer);
  const count = view.byteLength < 84 ? 0 : view.getUint32(80, true);
  if (count === 0 || count > 500000 || 84 + count * 50 > view.byteLength) throw new Error('not a binary STL');
  const vertices = new Float32Array(count * 9);
  for (let i = 0; i < count; ++i) {
    for (let k = 0; k < 9; ++k) vertices[i * 9 + k] = view.getFloat32(84 + i * 50 + 12 + k * 4, true) * scale[k % 3];
  }
  // fine: 그래픽카드가 그릴 것 (mesh3d.ts drawParts) — 원래 삼각형, 큰 메시는 2 mm 격자로. 돌려주는 성긴 것은 2D 와 WebGL 이 없을 때
  const withFine = (triangles: Triangles): Triangles => Object.assign(triangles, { fine: count <= kFine ? vertices : Float32Array.from(simplify(vertices, 0.002).flat(2)) });
  if (count <= kBudget) return withFine(Array.from({ length: count }, (_, i) => [0, 3, 6].map((k) => Array.from(vertices.subarray(i * 9 + k, i * 9 + k + 3)))));
  let best = simplify(vertices, kGrids[0]);
  for (const grid of kGrids.slice(1)) {
    const finer = simplify(vertices, grid);
    if (finer.length > kBudget) break;
    best = finer;
  }
  return withFine(best);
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
