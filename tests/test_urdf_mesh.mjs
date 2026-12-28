// URDF 메시 단순화 (src/web/front/src/draw/urdf_mesh.ts): 작은 부품이 사라지지 않고, 큰 메시는 줄고, 깨진 파일은 까닭을 낸다. node 로 돌린다
import assert from 'node:assert/strict';
import { meshParser, parseCollada, parseStl, rootLink, shapeTriangles, visualColor } from '../src/web/front/src/draw/urdf_mesh.ts';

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

assert.deepEqual(['/p/x.stl', '/p/x.STL?v=1', '/p/x.dae', '/p/x.obj?of=x.stl'].map((url) => meshParser(url) !== null), [true, true, true, false]);

// COLLADA: 노드의 자리 · 단위 · 배율, 재질마다 한 조각, 사각형은 둘로, 주석 안의 것은 없는 것
const dae = (nodes, faces = '<triangles material="m" count="1"><input semantic="NORMAL" source="#n" offset="1"/><input semantic="VERTEX" source="#v" offset="0"/><p>0 9 1 9 2 9</p></triangles><polylist count="1"><input semantic="VERTEX" source="#v" offset="0"/><vcount>4</vcount><p>0 1 2 3</p></polylist>') => `<?xml version="1.0"?><COLLADA version="1.4.1"><asset><unit name="cm" meter="0.01"/><up_axis>Y_UP</up_axis></asset>
  <library_effects><effect id="e"><profile_COMMON><technique sid="c"><lambert><diffuse><color>1 0.5 0 1</color></diffuse></lambert></technique></profile_COMMON></effect></library_effects>
  <library_materials><material id="red"><instance_effect url="#e"/></material></library_materials>
  <library_geometries><geometry id="g"><mesh><source id="s"><float_array count="12">0 0 0 100 0 0 100 100 0 0 100 0</float_array><technique_common><accessor source="#s" count="4" stride="3"/></technique_common></source>
    <vertices id="v"><input semantic="POSITION" source="#s"/></vertices>${faces}</mesh></geometry></library_geometries>
  <library_visual_scenes><visual_scene id="w">${nodes}</visual_scene></library_visual_scenes><scene><instance_visual_scene url="#w"/></scene></COLLADA>`;
const plate = '<instance_geometry url="#g"><bind_material><technique_common><instance_material symbol="m" target="#red"/></technique_common></bind_material></instance_geometry>';
const [red, plain] = parseCollada(dae(`<!-- <node> --><node><translate>0 0 10</translate><node><rotate>0 0 1 90</rotate>${plate}</node></node>`), [1, -1, 1]);
assert.deepEqual([red.color, plain.color, red.triangles.length, plain.triangles.length], [[1, 0.5, 0], null, 1, 2]);
[[0, 0, 0.1], [0, -1, 0.1], [-1, -1, 0.1]].forEach((point, i) => point.forEach((value, k) => assert.ok(Math.abs(red.triangles[0][i][k] - value) < 1e-6, String(red.triangles))));
assert.throws(() => parseCollada(dae('')), /no triangles/);
assert.throws(() => parseCollada(dae(`<node>${plate}</node>`, '<triangles><input semantic="VERTEX" source="#v" offset="0"/><p>0 1 7</p></triangles>')), /a vertex is not there/);
assert.throws(() => parseCollada('<COLLADA><asset></COLLADA>'), /not closed/);
assert.throws(() => parseCollada('<html></html>'), /not COLLADA/);

// 색: QColor::lighter(165) 와 같은 값
assert.deepEqual(visualColor('x', [0.8, 0, 0]), [255, 82, 82]);
assert.deepEqual(visualColor('x', [0.5, 0.5, 0.5]), [210, 210, 210]);
assert.deepEqual(visualColor('x', [0.7, 0.7, 0.7]), [255, 255, 255]);
assert.deepEqual(visualColor('x', [0, 0, 0]), [0, 0, 0]);
assert.deepEqual(visualColor('wheel_left_link'), [91, 96, 109]);
console.log('urdf_mesh ok');
