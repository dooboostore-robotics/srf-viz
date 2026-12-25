// artifacts/web/src/draw/point_boxes.ts 시험 (node): tests/core/test_point_boxes.cpp 와 같은 물음 · 같은 답.
import assert from 'node:assert/strict';
import { pointBoxes } from '../artifacts/web/src/draw/point_boxes.ts';

const cloud = (points) => ({ xyz: new Float32Array(points.flatMap((p) => p.slice(0, 3))), color: new Uint8Array(points.flatMap((p) => p[3] || [128, 128, 128])), count: points.length });
const floor = (step) => Array.from({ length: 1600 }, (_, i) => {
  const x = Math.floor(i / 40) - 20, y = (i % 40) - 20;
  return [(x + 0.5 + 0.3 * Math.sin(x * 7 + y)) * step, (y + 0.5 + 0.3 * Math.cos(x + y * 5)) * step, 0.4 * step];
});
for (const step of [0.005, 0.02, 0.03, 0.05]) assert.equal(pointBoxes(cloud(floor(step))).size.toFixed(4), step.toFixed(4));
assert.equal(pointBoxes(cloud(floor(0.03).flatMap((p) => [p, [p[0], p[1], p[2] + 0.001]]))).size.toFixed(4), '0.0300');

const cube = Array.from({ length: 27 }, (_, i) => [(i % 3 - 1) * 0.1 + 0.05, (Math.floor(i / 3) % 3 - 1) * 0.1 + 0.05, (Math.floor(i / 9) - 1) * 0.1 + 0.05]);
assert.equal(pointBoxes({ ...cloud(cube), size: 0.1 }).count, 54);
const one = pointBoxes({ ...cloud([[0.01, 0.01, 0.01, [16, 0, 0]], [0.02, 0.02, 0.02, [48, 0, 0]], [NaN, 0, 0]]), size: 0.1 });
assert.deepEqual([one.count, ...one.color.slice(0, 4), ...one.cell.slice(0, 3)], [6, 32, 0, 0, 0, 0, 0, 0]);
assert.equal(pointBoxes(cloud([])).count, 0);

// 최소 점 수: 점 2 개인 칸만 남고, 뺀 칸의 색이 옆 칸에 섞이지 않는다 (뺀 칸이 목록의 앞 · 뒤 끝이어도)
const sparse = [[-0.35, 0, 0, [255, 0, 0]], [0.01, 0.01, 0.01, [16, 0, 0]], [0.02, 0.02, 0.02, [48, 0, 0]], [0.15, 0.01, 0.01, [255, 0, 0]], [0.95, 0, 0, [255, 0, 0]]];
const two = pointBoxes({ ...cloud(sparse), size: 0.1, minPoints: 2 });
assert.deepEqual([two.count, ...two.color.slice(0, 3), ...two.cell.slice(0, 3)], [6, 32, 0, 0, 0, 0, 0]);
assert.equal(pointBoxes({ ...cloud(sparse), size: 0.1, minPoints: 3 }).count, 0);

// 같은 점 → C++ 와 같은 면 · 같은 차례 · 같은 색 (숫자는 tests/core/test_point_boxes.cpp 와 같다)
let seed = 1;
const random = () => (seed = (Math.imul(seed, 1103515245) + 12345) >>> 0) >>> 16;
const many = Array.from({ length: 20000 }, () => [random() / 32768 - 1, random() / 32768 - 1, random() / 131072 - 0.25, [random() & 255, random() & 255, random() & 255]]);
const digest = ({ count, cell, color }) => {
  let hash = 2166136261;
  for (let i = 0; i < count; ++i) for (const v of [...cell.slice(i * 3, i * 3 + 3), ...color.slice(i * 4, i * 4 + 4)]) hash = Math.imul(hash ^ v, 16777619) >>> 0;
  return [count, hash];
};
const digests = [[0.05, 1], [0.05, 3], [0.1, 1], [0.1, 20], [0, 2]].map(([size, minPoints]) => digest(pointBoxes({ ...cloud(many), size, minPoints })));
assert.deepEqual(digests, [[22168, 1155353276], [11132, 2962723497], [1300, 675152755], [18, 738498846], [22662, 3745245415]]);
