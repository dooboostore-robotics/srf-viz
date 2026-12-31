// src/web/front/src/draw/points3d.ts 시험 (node, WebGL 없이): PointCloud2 를 점으로 · 표시된 점 · 자리가 없는 점 · 움직인 카메라
import assert from 'node:assert/strict';
import { cloudReader, decodeCloud, drawCloudAt } from '../src/web/front/src/draw/points3d.ts';

const cloudOf = (rows, names = ['x', 'y', 'z', 'rgb']) => {
  const step = names.length * 4, view = new DataView(new ArrayBuffer(rows.length * step + 1), 1);  // not aligned, as in a message
  rows.forEach((row, i) => row.forEach((value, k) => (names[k] === 'rgb' ? view.setUint32(i * step + k * 4, value, true) : view.setFloat32(i * step + k * 4, value, true))));
  return { header: { stamp: 1, frame: 'camera' }, width: rows.length, height: 1, fields: names.map((name, k) => ({ name, offset: k * 4, datatype: 7 })), point_step: step, is_bigendian: false, data: new Uint8Array(view.buffer, 1) };
};

const cloud = cloudOf([[1, 2, 3, 0x102030], [NaN, 0, 0, 0xffffff], [4, 5, 6, 0x01aabbcc], [7, 8, 9, 0x405060]]);
const [plain, marked] = decodeCloud(cloud);
assert.deepEqual([plain.count, [...plain.xyz], [...plain.color]], [2, [1, 2, 3, 7, 8, 9], [16, 32, 48, 64, 80, 96]]);
assert.deepEqual([marked.count, [...marked.xyz], [...marked.color]], [1, [4, 5, 6], [170, 187, 204]]);
assert.equal(decodeCloud(cloud)[0], plain, 'read once');
assert.deepEqual([...decodeCloud(cloudOf([[1, 2, 3]], ['x', 'y', 'z']))[0].color], [180, 180, 180]);
assert.equal(cloudReader(cloudOf([[1, 2, 3]], ['x', 'y', 'z'])).colored, false);
// fields that do not stand on 4 bytes are read as well
const odd = cloudOf([[1, 2, 3, 0x102030]]), bytes = new Uint8Array(19);
bytes.set(odd.data, 1);
const [read] = decodeCloud({ ...odd, data: bytes, point_step: 19, fields: odd.fields.map((f) => ({ ...f, offset: f.offset + 1 })) });
assert.deepEqual([[...read.xyz], [...read.color]], [[1, 2, 3], [16, 32, 48]]);
for (const wrong of [{ is_bigendian: true }, { width: 5 }, { point_step: 0 }, { fields: [] }]) assert.equal(decodeCloud({ ...cloud, _points: undefined, ...wrong }), null);

// a quarter turn about z and a step: worked out again only when the camera moved, and then in a new array (the renderer uploads by the array)
const drawn = [], info = { drawPoints: (points) => drawn.push(points) };
const pose = { r: [0, -1, 0, 1, 0, 0, 0, 0, 1], t: [10, 0, 0] };
drawCloudAt(info, 'camera', cloud, pose);
drawCloudAt(info, 'camera', cloud, structuredClone(pose));
drawCloudAt(info, 'camera', cloud, { ...pose, t: [0, 0, 1] });
assert.deepEqual(drawn.map(({ key, count }) => [key, count]), Array(3).fill([['camera', 2], ['camera marked', 1]]).flat());
assert.deepEqual([...drawn[0].xyz], [8, 1, 3, 2, 7, 9]);
assert.equal(drawn[2].xyz, drawn[0].xyz);
assert.notEqual(drawn[4].xyz, drawn[0].xyz);
assert.deepEqual([...drawn[4].xyz], [-2, 1, 4, -8, 7, 10]);
drawCloudAt(info, 'camera', cloudOf([]), pose);
assert.equal(drawn.length, 6);
console.log('ok');
