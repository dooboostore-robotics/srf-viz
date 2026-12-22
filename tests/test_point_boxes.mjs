// www/point_boxes.js 시험 (node): tests/core/test_point_boxes.cpp 와 같은 물음 · 같은 답.
import assert from 'node:assert/strict';
import { pointBoxes } from '../www/point_boxes.js';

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
