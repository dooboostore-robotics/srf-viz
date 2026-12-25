// 색 점들을 상자로 (Style 'Boxes' · 'Voxels'): 점 → 칸 (floor(좌표 / 칸)) → 밖에 드러난 면만. Qt 의 src/core/point_boxes.cpp 와 같은 규칙 (까닭은 거기).
// points3d.ts 가 Worker 로 띄운다: 점 65 만 개면 몇백 ms 라 화면을 그리는 스레드에서 하지 않는다.
const MIN_SIZE = 0.005, MAX_FACES = 3000000;
const cellOf = (v: number, size: number) => Math.floor(v / size + 1e-3);

interface Cloud { xyz: Float32Array; color: Uint8Array; channels?: number; count: number; size?: number; minPoints?: number }
export interface Boxes { size: number; count: number; cell: Float32Array<ArrayBuffer>; color: Uint8Array<ArrayBuffer> }
type Inside = (i: number) => boolean;

function makeGrid(xyz: Float32Array, count: number, size: number, inside: Inside, minPoints = 1) {
  const low = [0, 0, 0], stride = [1, 1, 1];
  for (;; size *= 2) {
    const high = [-Infinity, -Infinity, -Infinity];
    low.fill(Infinity);
    for (let i = 0; i < count * 3; i += 3) if (inside(i)) for (let a = 0; a < 3; ++a) {
      const c = cellOf(xyz[i + a], size);
      if (c < low[a]) low[a] = c;
      if (c > high[a]) high[a] = c;
    }
    if (high[0] < low[0]) return { size, low, stride, keyOf: () => 0, keys: new Float64Array(0), open: new Uint8Array(0), faces: 0 };
    let cells = 1;
    for (let a = 0; a < 3; ++a) low[a] -= 1, stride[a] = cells, cells *= high[a] - low[a] + 2;
    if (cells < 9e15) break;  // double 열쇠가 정확한 범위 (2^53)
  }
  const keyOf = (i: number) => (cellOf(xyz[i], size) - low[0]) + (cellOf(xyz[i + 1], size) - low[1]) * stride[1] + (cellOf(xyz[i + 2], size) - low[2]) * stride[2];
  let keys = new Float64Array(count), n = 0;
  for (let i = 0; i < count * 3; i += 3) if (inside(i)) keys[n++] = keyOf(i);
  keys = keys.subarray(0, n).sort();
  let unique = 0;
  for (let i = 0, end = 0; i < n; i = end) {  // 같은 열쇠가 이어진 길이 = 그 칸의 점 수
    while (end < n && keys[end] === keys[i]) ++end;
    if (end - i >= minPoints) keys[unique++] = keys[i];
  }
  keys = keys.subarray(0, unique);
  const open = new Uint8Array(unique).fill(63);
  let faces = unique * 6;
  for (let a = 0; a < 3; ++a) for (let i = 0, j = 0; i < unique; ++i) {
    const next = keys[i] + stride[a];
    while (j < unique && keys[j] < next) ++j;
    if (j === unique) break;
    if (keys[j] !== next) continue;
    open[i] &= ~(2 << (a * 2));
    open[j] &= ~(1 << (a * 2));
    faces -= 2;
  }
  return { size, low, stride, keyOf, keys, open, faces };
}

// size 0 = 자동, minPoints: 점이 이만큼 든 칸만. 반환 { size, count (면), cell: Float32Array (면마다 칸 x y z), color: Uint8Array (r g b · 면 0..5 = -x +x -y +y -z +z) }
export function pointBoxes({ xyz, color: rgb, channels = 3, count, size = 0, minPoints = 1 }: Cloud): Boxes {
  const inside: Inside = (i) => Math.abs(xyz[i]) < 1e5 && Math.abs(xyz[i + 1]) < 1e5 && Math.abs(xyz[i + 2]) < 1e5;
  let grid = makeGrid(xyz, count, size > 0 ? Math.max(size, MIN_SIZE) : MIN_SIZE, inside, size > 0 ? minPoints : 1);
  if (!(size > 0)) {
    for (const mm of [10, 15, 20, 25, 30, 40, 50, 60, 80, 100]) {
      if (grid.faces <= grid.keys.length * 3) break;
      grid = makeGrid(xyz, count, mm * 0.001, inside);
    }
    if (minPoints > 1) grid = makeGrid(xyz, count, grid.size, inside, minPoints);  // 칸 크기는 모든 점으로 찾는다
  }
  while (grid.faces > MAX_FACES) grid = makeGrid(xyz, count, grid.size * 2, inside, minPoints);

  const { low, stride, keyOf, keys, open, faces } = grid;
  const sums = new Uint32Array(keys.length * 4);  // r g b 합 · 점 수
  for (let i = 0, c = 0; i < count * 3; i += 3, c += channels) if (inside(i)) {
    const key = keyOf(i);
    let from = 0, to = keys.length - 1;
    while (from < to) { const middle = (from + to) >> 1; if (keys[middle] < key) from = middle + 1; else to = middle; }
    if (keys[from] !== key) continue;  // 점이 모자라 뺀 칸
    sums[from * 4] += rgb[c], sums[from * 4 + 1] += rgb[c + 1], sums[from * 4 + 2] += rgb[c + 2], ++sums[from * 4 + 3];
  }
  const cell = new Float32Array(faces * 3), color = new Uint8Array(faces * 4);
  let at = 0;
  for (let i = 0; i < keys.length; ++i) {
    const z = Math.floor(keys[i] / stride[2]), rest = keys[i] - z * stride[2], y = Math.floor(rest / stride[1]), s = i * 4, points = sums[s + 3];
    for (let side = 0; side < 6; ++side) if (open[i] & (1 << side)) {
      cell.set([rest - y * stride[1] + low[0], y + low[1], z + low[2]], at * 3);
      color.set([sums[s] / points, sums[s + 1] / points, sums[s + 2] / points, side], at * 4);
      ++at;
    }
  }
  return { size: grid.size, count: faces, cell, color };
}

globalThis.onmessage = ({ data }: MessageEvent<Cloud & { key: string }>) => {
  const boxes = pointBoxes(data);
  globalThis.postMessage({ key: data.key, boxes }, { transfer: [boxes.cell.buffer, boxes.color.buffer] });
};
