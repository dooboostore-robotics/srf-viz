// 불러온 지도의 면에 남은 구멍을 보는 쪽에서 메운다 (파일도 로봇도 그대로). Qt 의 src/core/hole_fill.cpp 와 같은 규칙 · 같은 차례 (까닭은 거기).
// mesh3d.ts 가 Worker 로 띄운다: 삼각형 백만 개면 몇 초라 화면을 그리는 스레드에서 하지 않는다.
const TOLERANCE = 3e-5, CELL = 1e-4, MAX_LOOP = 1000;

// 이어 붙이기: 같은 꼭짓점이 블록마다 따로 온다 → id (꼭짓점 → 대표의 번호, -1 = 못 쓰는 좌표), from (대표 → 처음 나온 꼭짓점)
function weld(xyz: Float32Array) {
  const count = xyz.length / 3, id = new Int32Array(count).fill(-1), from = new Int32Array(count), next = new Int32Array(count);
  let size = 1, found = 0;
  while (size < count) size *= 2;
  const head = new Int32Array(size).fill(-1);
  const slot = (x: number, y: number, z: number) => (Math.imul(x, 73856093) ^ Math.imul(y, 19349663) ^ Math.imul(z, 83492791)) & (size - 1);
  const cell = [0, 0, 0], side = [0, 0, 0];
  for (let i = 0; i < count; ++i) {
    let usable = true;
    for (let a = 0; a < 3; ++a) {
      const v = xyz[i * 3 + a];
      if (!(Math.abs(v) < 1e5)) { usable = false; break; }
      cell[a] = Math.floor(v / CELL);
      const rest = v - cell[a] * CELL;
      side[a] = rest < TOLERANCE ? -1 : rest > CELL - TOLERANCE ? 1 : 0;
    }
    if (!usable) continue;
    for (let near = 0; near < 8 && id[i] < 0; ++near) {
      if ((near & 1 && !side[0]) || (near & 2 && !side[1]) || (near & 4 && !side[2])) continue;
      for (let r = head[slot(cell[0] + (near & 1 ? side[0] : 0), cell[1] + (near & 2 ? side[1] : 0), cell[2] + (near & 4 ? side[2] : 0))]; r >= 0; r = next[r]) {
        const j = from[r];
        if (Math.abs(xyz[i * 3] - xyz[j * 3]) <= TOLERANCE && Math.abs(xyz[i * 3 + 1] - xyz[j * 3 + 1]) <= TOLERANCE && Math.abs(xyz[i * 3 + 2] - xyz[j * 3 + 2]) <= TOLERANCE) { id[i] = r; break; }
      }
    }
    if (id[i] >= 0) continue;
    const at = slot(cell[0], cell[1], cell[2]);
    next[found] = head[at];
    from[found] = i;
    id[i] = head[at] = found++;
  }
  return { id, from: from.subarray(0, found) };
}

// xyz: Float32Array, color: Uint8Array (꼭짓점마다 4), triangles: Uint32Array, diameter: m
//   → { holes (메운 구멍의 수), edges (경계 모서리의 수), vertices (이어 붙인 뒤), position, normal (Int8 × 4), color (a = 불러온 채운 면), triangles }
export interface Surface { xyz: Float32Array; color: Uint8Array; triangles: Uint32Array; diameter: number }
export interface Patch {
  holes: number;
  edges: number;
  vertices: number;
  position: Float32Array<ArrayBuffer>;
  normal: Int8Array<ArrayBuffer>;
  color: Uint8Array<ArrayBuffer>;
  triangles: Uint32Array<ArrayBuffer>;
}
export function fillHoles({ xyz, color, triangles, diameter }: Surface): Patch {
  const { id, from } = weld(xyz), n = from.length;
  // 1) 법선 (붙은 삼각형 법선의 넓이 합) 과 모서리 (작은 번호 · 큰 번호 · 도는 방향)
  const sum = new Float64Array(n * 3);
  let keys = new Float64Array(triangles.length), used = 0;
  for (let t = 0; t + 2 < triangles.length; t += 3) {
    const a = id[triangles[t]], b = id[triangles[t + 1]], c = id[triangles[t + 2]];
    if (a < 0 || b < 0 || c < 0 || a === b || b === c || c === a) continue;
    const i = from[a] * 3, j = from[b] * 3, k = from[c] * 3;
    const ux = xyz[j] - xyz[i], uy = xyz[j + 1] - xyz[i + 1], uz = xyz[j + 2] - xyz[i + 2], vx = xyz[k] - xyz[i], vy = xyz[k + 1] - xyz[i + 1], vz = xyz[k + 2] - xyz[i + 2];
    const x = uy * vz - uz * vy, y = uz * vx - ux * vz, z = ux * vy - uy * vx;
    sum[a * 3] += x; sum[a * 3 + 1] += y; sum[a * 3 + 2] += z;
    sum[b * 3] += x; sum[b * 3 + 1] += y; sum[b * 3 + 2] += z;
    sum[c * 3] += x; sum[c * 3 + 1] += y; sum[c * 3 + 2] += z;
    keys[used++] = a < b ? (a * n + b) * 2 : (b * n + a) * 2 + 1;
    keys[used++] = b < c ? (b * n + c) * 2 : (c * n + b) * 2 + 1;
    keys[used++] = c < a ? (c * n + a) * 2 : (a * n + c) * 2 + 1;
  }
  for (let i = 0; i < n * 3; i += 3) {
    const length = Math.sqrt(sum[i] * sum[i] + sum[i + 1] * sum[i + 1] + sum[i + 2] * sum[i + 2]);
    if (length > 0) sum[i] /= length, sum[i + 1] /= length, sum[i + 2] /= length;
  }
  keys = keys.subarray(0, used).sort();
  // 2) 경계 모서리: 짝이 되는 반대 방향이 없는 것, 그 삼각형이 도는 방향으로 (한 모서리를 셋 넘게 써도 들고 나는 수가 맞아 고리가 안 끊긴다)
  let edges = 0;
  for (let i = 0, j = 0; i < used; i = j) {
    const edge = Math.floor(keys[i] / 2), low = Math.floor(edge / n), high = edge - low * n;
    let net = 0;
    for (; j < used && Math.floor(keys[j] / 2) === edge; ++j) net += keys[j] % 2 ? -1 : 1;
    for (; net > 0; --net) keys[edges++] = low * n + high;
    for (; net < 0; ++net) keys[edges++] = high * n + low;
  }
  keys = keys.subarray(0, edges).sort();
  const first = new Int32Array(n + 1), to = new Int32Array(edges);
  for (let i = 0; i < edges; ++i) {
    const start = Math.floor(keys[i] / n);
    ++first[start + 1];
    to[i] = keys[i] - start * n;
  }
  for (let i = 0; i < n; ++i) first[i + 1] += first[i];
  // 이미 있는 삼각형 (꼭짓점 셋이 다 경계에 있는 것만): 그 자리에 또 만들지 않는다 — 한 모서리에 셋째로 붙은 삼각형은 자기 둘레가 고리가 된다
  const same = (a: number, b: number, c: number) => [a, b, c].sort((p, q) => p - q).join(), there = new Set<string>(), edge = (r: number) => r >= 0 && first[r + 1] > first[r];
  for (let t = 0; t + 2 < triangles.length; t += 3) {
    const a = id[triangles[t]], b = id[triangles[t + 1]], c = id[triangles[t + 2]];
    if (edge(a) && edge(b) && edge(c)) there.add(same(a, b, c));
  }
  // 3) 따라가 고리로
  const cursor = first.slice(0, n), place = new Int32Array(n).fill(-1), path: number[] = [], made: number[] = [];
  let holes = 0;
  const close = (loop: number[]) => {
    if (loop.length < 3 || loop.length > MAX_LOOP) return;
    loop.reverse();  // 덮는 면은 이웃 삼각형과 반대로 돈다 → 앞면이 같은 쪽
    const m = loop.length, p = new Float64Array(m * 3), low = [Infinity, Infinity, Infinity], high = [-Infinity, -Infinity, -Infinity];
    for (let i = 0; i < m; ++i) for (let k = 0; k < 3; ++k) {
      const v = p[i * 3 + k] = xyz[from[loop[i]] * 3 + k];
      if (v < low[k]) low[k] = v;
      if (v > high[k]) high[k] = v;
    }
    const mx = (low[0] + high[0]) / 2, my = (low[1] + high[1]) / 2, mz = (low[2] + high[2]) / 2;
    let radius = 0, fx = 0, fy = 0, fz = 0, nx = 0, ny = 0, nz = 0;
    for (let i = 0; i < m; ++i) {
      const a = i * 3, b = (i + 1) % m * 3, x = p[a] - mx, y = p[a + 1] - my, z = p[a + 2] - mz;
      radius = Math.max(radius, Math.sqrt(x * x + y * y + z * z));
      const ux = p[a] - p[0], uy = p[a + 1] - p[1], uz = p[a + 2] - p[2], vx = p[b] - p[0], vy = p[b + 1] - p[1], vz = p[b + 2] - p[2];
      fx += uy * vz - uz * vy; fy += uz * vx - ux * vz; fz += ux * vy - uy * vx;
      nx += sum[loop[i] * 3]; ny += sum[loop[i] * 3 + 1]; nz += sum[loop[i] * 3 + 2];
    }
    if (!(2 * radius < diameter && fx * nx + fy * ny + fz * nz > 0)) return;  // 반대로 도는 고리는 떨어진 조각의 바깥 둘레다
    const before = made.length;
    const cost = new Float64Array(m * m), split = new Uint16Array(m * m);
    for (let span = 2; span < m; ++span) for (let i = 0; i + span < m; ++i) {
      const j = i + span, row = i * m, column = j * m, ax = p[i * 3], ay = p[i * 3 + 1], az = p[i * 3 + 2], vx = p[j * 3] - ax, vy = p[j * 3 + 1] - ay, vz = p[j * 3 + 2] - az;
      let best = Infinity, at = 0;
      for (let k = i + 1; k < j; ++k) {
        const ux = p[k * 3] - ax, uy = p[k * 3 + 1] - ay, uz = p[k * 3 + 2] - az, x = uy * vz - uz * vy, y = uz * vx - ux * vz, z = ux * vy - uy * vx;
        const c = cost[row + k] + cost[column + k] + Math.sqrt(x * x + y * y + z * z);
        if (c < best) best = c, at = k;
      }
      cost[row + j] = cost[column + i] = best;
      split[row + j] = at;
    }
    const todo = [[0, m - 1]];
    while (todo.length) {
      const [i, j] = todo.pop()!;
      if (j < i + 2) continue;
      const k = split[i * m + j];
      if (!there.has(same(loop[i], loop[k], loop[j]))) made.push(loop[i], loop[k], loop[j]);
      todo.push([i, k], [k, j]);
    }
    if (made.length > before) ++holes;
  };
  for (let start = 0; start < n;) {
    if (cursor[start] === first[start + 1]) { ++start; continue; }
    path.push(start);
    place[start] = 0;
    for (;;) {
      const here: number = path[path.length - 1];
      if (cursor[here] === first[here + 1]) break;  // 처음 자리로 돌아와 나갈 곳이 없다
      const step: number = to[cursor[here]++], seen = place[step];
      if (seen < 0) { place[step] = path.length; path.push(step); continue; }
      close(path.slice(seen));
      for (let i = seen + 1; i < path.length; ++i) place[path[i]] = -1;
      path.length = seen + 1;
    }
    for (const i of path) place[i] = -1;
    path.length = 0;
  }
  // 4) 메운 삼각형만, 자기 꼭짓점과 함께 (색 · 법선은 구멍 가의 것)
  const own = new Map<number, number>(), index = new Uint32Array(made.length);
  for (let i = 0; i < made.length; ++i) {
    if (!own.has(made[i])) own.set(made[i], own.size);
    index[i] = own.get(made[i])!;
  }
  const position = new Float32Array(own.size * 3), normal = new Int8Array(own.size * 4), tint = new Uint8Array(own.size * 4);
  for (const [r, i] of own) for (let k = 0; k < 3; ++k) {
    position[i * 3 + k] = xyz[from[r] * 3 + k];
    normal[i * 4 + k] = Math.round(sum[r * 3 + k] * 127);
    tint[i * 4 + k] = color[from[r] * 4 + k];
  }
  for (let i = 3; i < tint.length; i += 4) tint[i] = 102;  // 불러온 지도의 채운 면 (0.4)
  return { holes, edges, vertices: n, position, normal, color: tint, triangles: index };
}

globalThis.onmessage = ({ data }: MessageEvent<Surface>) => {
  const patch = fillHoles(data);
  globalThis.postMessage(patch, { transfer: [patch.position.buffer, patch.normal.buffer, patch.color.buffer, patch.triangles.buffer] });
};
