// artifacts/web/src/draw/splats3d.ts 시험 (node, WebGL 없이): 메시지를 배열로 · 빈 것 · 묶기 · 차례 · 3D 화면의 카메라와 같은 자리
import assert from 'node:assert/strict';
import { SplatCloud, decodeSplats, orbitPose, packSplats, sortSplats, strideOf } from '../artifacts/web/src/draw/splats3d.ts';

const names = ['x', 'y', 'z', 'nx', 'f_dc_0', 'f_dc_1', 'f_dc_2', ...Array.from({ length: 9 }, (_, k) => 'f_rest_' + k), 'opacity', 'scale_0', 'scale_1', 'scale_2', 'rot_0', 'rot_1', 'rot_2', 'rot_3'];
const part = (rows) => ({ header: { stamp: 1, frame: 'map' }, width: rows.length, height: 1, fields: names.map((name, k) => ({ name, offset: k * 4, datatype: 7 })), point_step: names.length * 4, is_bigendian: false, data: new Uint8Array(new Float32Array(rows.flat()).buffer) });
const row = (i) => names.map((_, k) => i * 100 + k);

const all = decodeSplats(part([row(0), row(1), row(2)]));
assert.equal(all.degree, 1);
assert.deepEqual([...all.positions], [0, 1, 2, 100, 101, 102, 200, 201, 202]);
assert.deepEqual([...all.harmonics.slice(12, 24)], Array.from({ length: 12 }, (_, k) => 104 + k));
assert.deepEqual([...all.rotations.slice(8)], [220, 221, 222, 223]);
assert.throws(() => decodeSplats({ ...part([row(0)]), fields: [] }), /missing field/);
assert.throws(() => decodeSplats({ ...part([row(0)]), data: new Uint8Array(8) }), /layout/);

// 묶기: 자리는 그대로, 크기 · 불투명도는 칸 안에서
const packed = packSplats({ degree: 0, positions: new Float32Array([1, 2, 3]), scales: new Float32Array([-4, -5, -6]), rotations: new Float32Array([2, 0, 0, 0]), opacities: new Float32Array([0]), harmonics: new Float32Array([0, 1, -1]) });
assert.equal(packed.words.length, strideOf(0));
assert.deepEqual([...new Float32Array(packed.words.buffer, 0, 3)], [1, 2, 3]);
assert.equal(packed.words[6], 128);
assert.ok(Math.abs((packed.words[4] & 1023) / 1023 * (packed.scaleHigh + 9) - 9 + 4) < (packed.scaleHigh + 9) / 1023);
assert.throws(() => packSplats({ degree: 1, positions: new Float32Array(3), scales: new Float32Array(3), rotations: new Float32Array(4), opacities: new Float32Array(1), harmonics: new Float32Array(3) }), /lengths/);

// 뒤에서 앞으로, 카메라 뒤 · NaN 은 뺀다
const order = new Uint32Array(5);
assert.equal(sortSplats(new Float32Array([0, 0, 2, 0, 0, 5, 0, 0, -1, 0, 0, NaN, 0, 0, 3]), [0, 0, 1, 0], order), 3);
assert.deepEqual([...order.slice(0, 3)], [1, 4, 0]);

// 새 것이 앞의 것을 대신하고, 빈 것이면 비운다
const cloud = new SplatCloud(), one = part([row(0)]);
cloud.apply(part([row(0), row(1)]));
cloud.apply(one);
assert.equal(cloud.coming, one);
cloud.apply(part([]));
assert.deepEqual([cloud.coming, cloud.empty, cloud.ready()], [null, true, false]);

// 3D 화면의 투영 (points3d.js 의 PROJECT) 과 같은 화소
const camera = { yaw: 0.7, pitch: 0.9, distance: 6, tx: 1, ty: -2, tz: 0.3 }, frame = { x: 0.4, y: 0.2, z: 0.1, yaw: -0.5 }, [w, h, ratio] = [800, 500, 2];
const { rotation: r, translation: t, fx, fy, cx, cy } = orbitPose(camera, w, h, ratio, frame);
for (const q of [[0, 0, 0], [1.5, -0.7, 0.4], [-2, 3, 1]]) {
  const y = [0, 1, 2].map((i) => r[i * 3] * q[0] + r[i * 3 + 1] * q[1] + r[i * 3 + 2] * q[2] + t[i]);
  const p = [frame.x + Math.cos(frame.yaw) * q[0] - Math.sin(frame.yaw) * q[1], frame.y + Math.sin(frame.yaw) * q[0] + Math.cos(frame.yaw) * q[1], frame.z - camera.tz + q[2]];
  const dx = p[0] - camera.tx, dy = p[1] - camera.ty, rx = Math.cos(camera.yaw) * dx + Math.sin(camera.yaw) * dy, ry = -Math.sin(camera.yaw) * dx + Math.cos(camera.yaw) * dy, k = Math.min(w, h) * 0.95;
  const depth = ry * Math.sin(camera.pitch) - p[2] * Math.cos(camera.pitch) + camera.distance, clip = [2 * k * rx / w / depth, 2 * k * (ry * Math.cos(camera.pitch) + p[2] * Math.sin(camera.pitch)) / h / depth - 0.12];
  assert.ok(Math.abs(y[2] - depth) < 1e-9);
  assert.ok(Math.abs(fx * y[0] / y[2] + cx + 0.5 - (clip[0] + 1) / 2 * w * ratio) < 1e-6 && Math.abs(fy * y[1] / y[2] + cy + 0.5 - (1 - clip[1]) / 2 * h * ratio) < 1e-6);
}
console.log('ok');
