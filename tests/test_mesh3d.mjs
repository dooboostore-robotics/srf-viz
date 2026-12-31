// src/web/front/src/draw/mesh3d.ts 시험 (node): nvblox_msgs/Mesh 의 바이트 풀기 (배치는 srf-engine src/net/topic_codec.cpp) · 블록 바꾸기. C++ 쪽은 tests/core/test_block_mesh.cpp
import assert from 'node:assert/strict';
import { BlockMesh, decodeMesh } from '../src/web/front/src/draw/mesh3d.ts';

const reader = (bytes) => {  // app.js 의 Reader 와 같은 모양
  const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  let at = 0;
  const next = (get, size) => () => { const value = view[get](at, true); at += size; return value; };
  const self = { u8: next('getUint8', 1), u16: next('getUint16', 2), u32: next('getUint32', 4), f32: next('getFloat32', 4), f64: next('getFloat64', 8),
    bytes: (n) => { if (at + n > bytes.length) throw new RangeError(); at += n; return bytes.subarray(at - n, at); }, remaining: () => bytes.length - at };
  self.str = () => new TextDecoder().decode(self.bytes(self.u16()));
  return self;
};
const le = (value, size) => Array.from({ length: size }, (_, k) => value >>> 8 * k & 255);
const f32 = (...values) => [...new Uint8Array(new Float32Array(values).buffer)];
const planes = (values, size) => Array.from({ length: size }, (_, k) => values.map((value) => value >>> 8 * k & 255)).flat();

// 블록 둘: 법선 · 색이 있는 사각형 (1 m, 가운데 원점) 과 지우는 블록
const quad = { x: [0, 65535, 65535, 0], y: [0, 0, 65535, 65535], z: [0, 0, 0, 0] };
const steps = (wide) => [0, 1, 1, -2, 2, 1].map((step) => (wide ? step >>> 0 : step & 0xffff));  // 번호 0 1 2 0 2 3 의 차
const message = ({ seq = 1, clear = 1, wide = false, normals = true } = {}) => new Uint8Array([
  ...new Uint8Array(new Float64Array([12.5]).buffer), ...le(3, 2), ...new TextEncoder().encode('map'), ...le(seq, 4), ...f32(0.24), clear, wide ? 4 : 2, ...le(2, 4),
  ...le(0, 4), ...le(-1, 4), ...le(2, 4), ...le(4, 4), ...le(2, 4), normals ? 3 : 2, ...f32(-0.5, -0.5, 0.25), ...f32(1, 1, 0),
  ...le(-9, 4), ...le(0, 4), ...le(0, 4), ...le(0, 4), ...le(0, 4), 0, ...f32(0, 0, 0), ...f32(0, 0, 0),
  ...planes(quad.x, 2), ...planes(quad.y, 2), ...planes(quad.z, 2),
  ...(normals ? [0, 0, 0, 0, 0, 0, 0, 0, 129, 129, 129, 129] : []),
  10, 20, 30, 40, 1, 2, 3, 4, 5, 6, 7, 8, 255, 255, 230, 128, ...planes(steps(wide), wide ? 4 : 2)]);

for (const wide of [false, true]) {
  const { header, seq, blockSize, clear, blocks } = decodeMesh(reader(message({ wide })));
  assert.deepEqual([header.frame, header.stamp, seq, blockSize.toFixed(2), clear, blocks.length], ['map', 12.5, 1, '0.24', true, 2]);
  assert.deepEqual(blocks[0].index, [0, -1, 2]);
  assert.deepEqual([...blocks[0].position], [-0.5, -0.5, 0.25, 0.5, -0.5, 0.25, 0.5, 0.5, 0.25, -0.5, 0.5, 0.25]);
  assert.deepEqual([...blocks[0].normal.slice(0, 4)], [0, 0, -127, 0]);
  assert.deepEqual([...blocks[0].color.slice(8, 12)], [30, 3, 7, 230]);
  assert.deepEqual([...blocks[0].triangles], [0, 1, 2, 0, 2, 3]);
  assert.deepEqual([blocks[1].index[0], blocks[1].position.length], [-9, 0]);
}
assert.deepEqual([...decodeMesh(reader(message({ normals: false }))).blocks[0].normal.slice(0, 3)], [0, 0, 127]);  // 삼각형에서 구한다
assert.throws(() => decodeMesh(reader(message().slice(0, -1))), RangeError);

const mesh = new BlockMesh();
assert.equal(mesh.apply(decodeMesh(reader(message()))), true);
assert.equal(mesh.triangles, 2);
assert.deepEqual(mesh.bounds(), { low: [-0.5, -0.5, 0.25], high: [0.5, 0.5, 0.25] });
const next = decodeMesh(reader(message({ seq: 2, clear: 0 })));
next.blocks = [{ ...next.blocks[1], index: [0, -1, 2] }];  // 꼭짓점이 없는 블록 = 지우기
assert.equal(mesh.apply(next), true);
assert.deepEqual([mesh.triangles, mesh.bounds()], [0, null]);
assert.equal(mesh.apply({ ...next, seq: 4 }), false);  // 3 이 빠졌다
{ // 구독 → get_mesh → 더 새 것만 (C++ block_mesh_joins_the_whole_with_what_came_meanwhile 와 같다): 메시지 seq 는 블록 (seq, 0, 0) 을 더한다
  const change = (seq, clear = false) => ({ seq, clear, blockSize: 10, header: { frame: 'map' }, blocks: [{ index: [seq, 0, 0], position: new Float32Array(9), normal: new Int8Array(12), color: new Uint8Array(12), triangles: new Uint32Array([0, 1, 2]) }] });
  const whole = (seq) => ({ ...change(seq, true), blocks: Array.from({ length: seq }, (_, i) => change(i + 1).blocks[0]) });
  for (const answered of [4, 5, 6, 7]) {
    const late = new BlockMesh();
    late.waitWhole();
    for (const seq of [5, 6, 7]) assert.equal(late.apply(change(seq)), true);
    assert.equal(late.triangles, 0);
    assert.equal(late.applyWhole(whole(answered)), true);
    assert.equal(late.triangles, 7);
    assert.deepEqual([late.apply(change(7)), late.apply(change(8)), late.apply(change(10)), late.triangles], [true, true, false, 8]);
    assert.deepEqual([late.apply(change(11)), late.applyWhole(whole(9)), late.triangles], [true, true, 11]);
  }
  { // 답이 먼저 왔다 (서비스와 토픽은 소켓이 다르다): 답에 든 옛 것이 뒤늦게 와도 그대로고, 그다음 것은 들어간다
    const late = new BlockMesh();
    late.waitWhole();
    assert.equal(late.applyWhole(whole(9)), true);
    for (const seq of [7, 8, 9]) assert.equal(late.apply({ ...change(seq), blocks: [{ ...change(seq).blocks[0], position: new Float32Array(), triangles: new Uint32Array() }] }), true);  // 옛 것이 지우라 한 블록
    assert.deepEqual([late.triangles, late.apply(change(10)), late.triangles], [9, true, 10]);
  }
  const late = new BlockMesh();
  late.waitWhole();
  late.apply(change(5));
  assert.deepEqual([late.applyWhole(whole(3)), late.applyWhole(whole(4)), late.triangles], [false, true, 5]);
  late.waitWhole();
  assert.deepEqual([late.apply(change(1, true)), late.apply(change(2)), late.applyWhole(whole(9)), late.triangles], [true, true, true, 2]);  // 노드가 다시 켜졌다
}
mesh.setBlock({ index: [0, 0, 0], position: new Float32Array(9), normal: new Int8Array(12), color: new Uint8Array(12), triangles: new Uint32Array([0, 1, 3]) }, 0.24);
assert.equal(mesh.triangles, 0);  // 꼭짓점을 벗어난 번호
