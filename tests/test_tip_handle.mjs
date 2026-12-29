// The handle at the tip of an arm (src/web/front/src/draw/tip_handle.ts), looked at from above: x to the right, y up, 1000 px a metre.   node tests/test_tip_handle.mjs
import assert from 'node:assert/strict';
import { place } from '../src/web/front/src/draw/pose.ts';
import { TipHandle } from '../src/web/front/src/draw/tip_handle.ts';

const scene = { project: ([x, y]) => ({ x: 1000 * x, y: -1000 * y, depth: 1 }), axes: () => ({ right: [1, 0, 0], up: [0, 1, 0], away: [0, 0, -1] }), metresPerPixel: () => 0.001 };
const near = (a, b) => a.flat().forEach((value, i) => assert.ok(Math.abs(value - b.flat()[i]) < 1e-9, `${a} is not ${b}`));
const tip = [[1, 0, 0, 0.3], [0, 1, 0, 0], [0, 0, 1, 0.2], [0, 0, 0, 1]];
const handle = new TipHandle(scene, { size: 0.1, turns: [2], ahead: 0, across: 1 }), grip = { open: 0.01, least: 0, most: 0.027, label: '' };

assert.deepEqual(handle.pick(tip, grip, 300, 0, false), { kind: 'free' });
assert.deepEqual(handle.pick(tip, grip, 300, -90, false), { kind: 'along', axis: 1 });
assert.deepEqual(handle.pick(tip, grip, 340, -22, false), { kind: 'finger', side: 1 });
assert.deepEqual(handle.pick(tip, grip, 340, 22, false), { kind: 'finger', side: -1 });
assert.notEqual(handle.pick(tip, null, 340, -22, false)?.kind, 'finger');  // an arm without a gripper
assert.deepEqual(handle.pick(tip, grip, 300 - 45, -45, false), { kind: 'around', axis: 2 });
assert.equal(new TipHandle(scene, { size: 0.1, turns: [], ahead: 0, across: 1 }).pick(tip, grip, 300 - 45, -45, false), null);  // an arm that cannot turn that way
assert.equal(handle.pick(tip, grip, 200, 200, false), null);

near(place(handle.drag(tip, { kind: 'free' }, { x: 300, y: 0 }, 320, -30)), [0.32, 0.03, 0.2]);
near(place(handle.drag(tip, { kind: 'along', axis: 0 }, { x: 390, y: 0 }, 400, -30)), [0.31, 0, 0.2]);
near(handle.drag(tip, { kind: 'along', axis: 2 }, { x: 300, y: 0 }, 400, -30), tip);  // that arrow points at the eye
near(handle.drag(tip, { kind: 'around', axis: 2 }, { x: 364, y: 0 }, 300, -64), [[0, -1, 0, 0.3], [1, 0, 0, 0], [0, 0, 1, 0.2], [0, 0, 0, 1]]);  // a quarter to the left
near([handle.open(tip, grip, 1, 50, -5), handle.open(tip, grip, -1, 0, 5), handle.open(tip, grip, 1, 0, 5)], [0.015, 0.015, 0.005]);  // both fingers open outwards
near([handle.open(tip, grip, 1, 0, -500), handle.open(tip, grip, 1, 0, 500)], [0.027, 0]);
console.log('tip_handle ok');
