// artifacts/web/src/draw/hole_fill.ts 시험 (node): tests/core/test_hole_fill.cpp 와 같은 물음 · 같은 답.
import assert from 'node:assert/strict';
import { fillHoles } from '../artifacts/web/src/draw/hole_fill.ts';

// 1 cm 격자에 4 cm 구멍 · 20 cm 구멍 · 떨어진 조각 (둘레는 작지만 구멍이 아니다). split: 블록처럼 넷으로 나눠 꼭짓점을 따로 두고 0.012 mm 까지 흔든다
// fins: 작은 구멍의 네 귀에 세운 삼각형 — 한 모서리를 셋이 쓴다. 그리고 있는 삼각형 하나를 뒤집어 한 번 더: 그 둘레를 또 덮으면 안 된다. rough: 높이를 2 cm 까지 흔든다
const SIDE = 60;
const open = (x, y) => (x >= 5 && x < 9 && y >= 5 && y < 9) || (x >= 25 && x < 45 && y >= 25 && y < 45) || x === 50 || (x > 50 && y > 3);
function sheet({ split = false, fins = false, rough = false } = {}) {
  let seed = 1;
  const lift = Array.from({ length: SIDE * SIDE }, () => (seed = (Math.imul(seed, 1103515245) + 12345) >>> 0) >>> 16).map((v) => (rough ? v * 0.02 / 65536 : 0));
  const xyz = [], color = [], triangles = [], known = new Map();
  const vertex = (part, x, y, z = 0) => {
    const key = [part, x, y, z].join();
    if (!known.has(key)) {
      known.set(key, known.size);
      xyz.push(x * 0.01 + part * 4e-6, y * 0.01 - part * 4e-6, 0.5 + lift[y * SIDE + x] + z + part * 2e-6);
      color.push(x, y, 128, 230);
    }
    return known.get(key);
  };
  for (let y = 0; y + 1 < SIDE; ++y) for (let x = 0; x + 1 < SIDE; ++x) if (!open(x, y)) {
    const part = split ? (x >= 7 ? 1 : 0) + (y >= 7 ? 2 : 0) : 0;
    const a = vertex(part, x, y), b = vertex(part, x + 1, y), c = vertex(part, x + 1, y + 1), d = vertex(part, x, y + 1);
    triangles.push(a, b, c, a, c, d);
  }
  if (fins) triangles.push(...[[15, 15], [16, 16], [16, 15]].map(([x, y]) => vertex(split ? 3 : 0, x, y)));
  if (fins) for (const [x, y, away] of [[5, 5, -1], [9, 5, 1], [5, 9, -1], [9, 9, 1]]) triangles.push(vertex(0, x + away, y), vertex(0, x, y), vertex(0, x, y, 0.01));
  return { xyz: new Float32Array(xyz), color: new Uint8Array(color), triangles: new Uint32Array(triangles) };
}

for (const shape of [{}, { split: true }, { fins: true }, { split: true, fins: true }]) {
  const { holes, vertices, position, color, triangles } = fillHoles({ ...sheet(shape), diameter: 0.1 });
  assert.deepEqual([holes, triangles.length / 3, position.length / 3], [1, 14, 16]);  // 16 모서리 → 14 삼각형, 세운 삼각형은 그대로
  assert.equal(vertices, shape.fins ? 2739 : 2735);  // 나뉜 꼭짓점이 다시 하나가 됐다
  let area = 0;
  for (let t = 0; t < triangles.length; t += 3) {
    const [a, b, c] = [...triangles.slice(t, t + 3)].map((i) => position.slice(i * 3, i * 3 + 3));
    const up = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]);
    assert.ok(up >= -1e-7);  // 둘레의 면과 같은 쪽
    area += up / 2;
  }
  assert.ok(Math.abs(area - 0.0016) < 1e-5);
  assert.deepEqual([color[2], color[3]], [128, 102]);
}
assert.equal(fillHoles({ ...sheet({ split: true }), diameter: 0.3 }).holes, 2);  // 20 cm 구멍을 담는 공은 28 cm
assert.equal(fillHoles({ ...sheet({ split: true }), diameter: 0.01 }).triangles.length, 0);
assert.equal(fillHoles({ xyz: new Float32Array([NaN, 0, 0, 1, 0, 0, 0, 1, 0]), color: new Uint8Array(12), triangles: new Uint32Array([0, 1, 2]), diameter: 5 }).holes, 0);

// 울퉁불퉁한 면 → C++ (tests/core/test_hole_fill.cpp) · 재구성 노드의 fill_holes (srf-point-cloud-reconstruction tests/test_tsdf_map.cpp) 와 같은 삼각형들. 차례와 무관하게 센다
const digest = ({ position, triangles }) => {
  let sum = 0;
  for (let t = 0; t < triangles.length; t += 3) {
    const at = [0, 1, 2].map((k) => Math.round(position[triangles[t + k] * 3] * 100) + 100 * Math.round(position[triangles[t + k] * 3 + 1] * 100)), low = at.indexOf(Math.min(...at));
    let hash = 2166136261;
    for (let k = 0; k < 3; ++k) hash = Math.imul(hash ^ at[(low + k) % 3], 16777619) >>> 0;
    sum = (sum + hash) >>> 0;
  }
  return [triangles.length / 3, sum];
};
for (const split of [false, true]) {
  const digests = [0.1, 0.3].map((diameter) => digest(fillHoles({ ...sheet({ split, fins: true, rough: true }), diameter })));
  assert.deepEqual(digests, [[14, 959097545], [92, 1454565287]]);
}
