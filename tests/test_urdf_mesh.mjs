// URDF 메시 단순화 (src/web/front/src/draw/urdf_mesh.ts): 작은 부품이 사라지지 않고, 큰 메시는 줄고, 깨진 파일은 까닭을 낸다. node 로 돌린다
import assert from 'node:assert/strict';
import { isStl, parseStl, rootLink, shapeTriangles, visualColor } from '../src/web/front/src/draw/urdf_mesh.ts';

function stl(triangles) {
  const view = new DataView(new ArrayBuffer(84 + triangles.length * 50));
  view.setUint32(80, triangles.length, true);
  triangles.forEach((triangle, i) => triangle.flat().forEach((value, k) => view.setFloat32(84 + i * 50 + 12 + k * 4, value, true)));
  return view.buffer;
}
// 반지름 r (mm) 의 공을 촘촘히
function ball(r, n) {
  const at = (i, j) => [r * Math.sin(i * Math.PI / n) * Math.cos(j * 2 * Math.PI / n), r * Math.sin(i * Math.PI / n) * Math.sin(j * 2 * Math.PI / n), r * Math.cos(i * Math.PI / n)];
  const out = [];
  for (let i = 0; i < n; ++i) for (let j = 0; j < n; ++j) out.push([at(i, j), at(i + 1, j), at(i + 1, j + 1)], [at(i, j), at(i + 1, j + 1), at(i, j + 1)]);
  return out;
}
const reach = (triangles) => Math.max(...triangles.flat().map((p) => Math.hypot(...p)));

const mm = [0.001, 0.001, 0.001];
const screw = parseStl(stl(ball(4, 60)), mm);     // 지름 8 mm: 12 mm 격자면 사라진다
assert.ok(screw.length > 8 && Math.abs(reach(screw) - 0.004) < 0.002, `나사 ${screw.length}`);
const body = parseStl(stl(ball(300, 120)), mm);   // 지름 60 cm: 줄어든다
assert.ok(body.length < 120 * 120 * 2 && Math.abs(reach(body) - 0.3) < 0.012);
const few = parseStl(stl(ball(4, 6)), mm);        // 원래 적으면 그대로
assert.equal(few.length, 72);
assert.equal(few.fine.length, 72 * 9);
assert.equal(screw.fine.length, 60 * 60 * 2 * 9);  // 그래픽카드 것은 원래대로
assert.ok(body.fine.length > body.length * 9 && body.fine.length <= 120 * 120 * 2 * 9);
assert.throws(() => parseStl(new TextEncoder().encode('solid ascii'.padEnd(200)).buffer), /STL/);
assert.throws(() => parseStl(new ArrayBuffer(3)), /STL/);

assert.equal(shapeTriangles({ type: 'box', size: [1, 2, 3] }).length, 12);
assert.ok(Math.abs(reach(shapeTriangles({ type: 'cylinder', radius: 3, length: 8 })) - 5) < 1e-9);
assert.ok(Math.abs(reach(shapeTriangles({ type: 'sphere', radius: 2 })) - 2) < 1e-9);

// 그리는 기준: base_link 가 먼저 (base_footprint 가 뿌리여도), 없으면 URDF 의 뿌리
assert.equal(rootLink(['base_footprint', 'base_link', 'arm'], [{ child: 'base_link' }, { child: 'arm' }]), 'base_link');
assert.equal(rootLink(['hand', 'arm', 'world'], [{ child: 'arm' }, { child: 'hand' }]), 'world');

assert.deepEqual(['/p/x.stl', '/p/x.STL?v=1', '/p/x.dae', '/p/x.dae?of=x.stl'].map(isStl), [true, true, false, false]);

// 색: QColor::lighter(165) 와 같은 값
assert.deepEqual(visualColor('x', [0.8, 0, 0]), [255, 82, 82]);
assert.deepEqual(visualColor('x', [0.5, 0.5, 0.5]), [210, 210, 210]);
assert.deepEqual(visualColor('x', [0.7, 0.7, 0.7]), [255, 255, 255]);
assert.deepEqual(visualColor('x', [0, 0, 0]), [0, 0, 0]);
assert.deepEqual(visualColor('wheel_left_link'), [91, 96, 109]);
console.log('urdf_mesh ok');
