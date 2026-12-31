// src/web/front/src/draw/ShapePainter.ts 시험 (node): 도형의 선 · 면이 보이는 것만, 먼 면부터
import assert from 'node:assert/strict';
import { ShapePainter } from '../src/web/front/src/draw/ShapePainter.ts';

const drawn = [];
const context = new Proxy({}, { get: (_, name) => (...values) => drawn.push([name, ...values]), set: (_, name, value) => drawn.push([name, value]) > 0 });
const painter = new ShapePainter(context, ([x, y, z]) => (z < 0 ? null : { x: x * 10, y: y * 10, depth: z }));  // from above, what is under the floor is behind the eye
const take = () => drawn.splice(0), count = (calls, name) => calls.filter(([called]) => called === name).length;
const here = [[1, 0, 0, 0], [0, 1, 0, 0], [0, 0, 1, 0], [0, 0, 0, 1]];
const box = { name: 'base', type: 'box', corners: [0, 1].flatMap((x) => [0, 1].flatMap((y) => [0, 1].map((z) => [x, y, z]))) };

painter.primitive(box, 'red');
let calls = take();
assert.deepEqual([count(calls, 'stroke'), count(calls, 'fill'), count(calls, 'lineTo')], [1, 1, 12 + 3]);
assert.deepEqual(calls.filter(([name]) => name === 'fillStyle'), [['fillStyle', 'red']]);
painter.primitive(box, 'red', ([x, y, z]) => [x, y, z - 0.5]);
assert.equal(count(take(), 'lineTo'), 0, 'half behind the eye');
painter.primitive({ name: 'wheel', type: 'cylinder', transform: here.map((row, i) => (i === 2 ? [0, 0, 1, 1] : row)), radius: 1, length: 1 }, '');
assert.equal(count(take(), 'lineTo'), 14 * 3 + 13);
painter.primitive({ name: 'ball', type: 'sphere', center: [1, 2, 3], radius: 0.5 }, '', ([x, y, z]) => [x + 1, y, z]);
assert.deepEqual(take().find(([name]) => name === 'arc'), ['arc', 20, 20, 5, 0, Math.PI * 2]);

const flat = (z) => [[0, 0, z], [1, 0, z], [0, 1, z]];
painter.parts([{ transform: here, triangles: [flat(1)], color: [100, 100, 100] }, { transform: here, triangles: [flat(2), [[0, 0, 1], [0, 0, 1], [1, 1, 1]]] }], { alpha: 0.5 });
calls = take();
const shade = 0.5 + 0.5 * 0.82, grey = (...rgb) => `rgba(${rgb.map((value) => Math.round(value * shade))},0.5)`;
assert.deepEqual(calls.filter(([name]) => name === 'fillStyle').map(([, style]) => style), [grey(185, 195, 210), grey(100, 100, 100)], 'the far one first, no face without an area');
console.log('ok');
