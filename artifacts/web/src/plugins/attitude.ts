import { tr } from '../utils/i18n.ts';
import { element } from './util.ts';
import { axisLines } from './time_chart.ts';

// 휴대폰의 지금 자세: 상자 하나와 그 x · y · z 축, 바닥의 원. 화면 쪽이 front, 화면을 볼 때의 오른쪽이 right, 위쪽이 top 이다. Qt 의 qt/attitude_view.hpp 와 같은 그림.
//   const view = attitude(parent, [0.5, 1, 0.07]);   // 상자의 가로 (x) · 세로 (y) · 두께 (z) 비율. 앞면 (+z) 이 밝다 — 휴대폰의 화면
//   view.set({ x, y, z, w });   view.set(null);      // null = 방향 값이 없다
const A = -0.55, E = 0.4;  // 보는 쪽: 옆으로 · 위에서 (rad)
type Vector = readonly number[];  // x y z
export interface Quaternion { x: number; y: number; z: number; w: number }
const RIGHT = [Math.cos(A), Math.sin(A), 0], UP = [-Math.sin(A) * Math.sin(E), Math.cos(A) * Math.sin(E), Math.cos(E)];
const BACK = [Math.sin(A) * Math.cos(E), -Math.cos(A) * Math.cos(E), Math.sin(E)];  // 장면 → 눈
const ENDS: readonly [string | null, string][] = [['left', 'x right'], ['bottom', 'y top'], [null, 'z']];  // 축의 - · + 끝에 적는 글. front · back 은 면에 적는다
const dot = (a: Vector, b: Vector) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];

// 회전의 세 열 (장치 축을 바깥에서 본 방향)
export function axesOf({ x, y, z, w }: Quaternion): number[][] {
  return [[1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w)],
    [2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w)],
    [2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y)]];
}

export function attitude(parent: ParentNode, box: Vector) {
  const canvas = element('canvas');
  canvas.style.cssText = 'display:block; width:100%; height:100%;';
  canvas.setAttribute('role', 'img');
  canvas.setAttribute('aria-label', tr('Attitude of the device'));
  parent.append(canvas);
  let latest: Quaternion | null = null, dirty = true;
  const draw = () => {
    const width = canvas.clientWidth, height = canvas.clientHeight, ratio = window.devicePixelRatio || 1;
    if (canvas.width !== Math.round(width * ratio) || canvas.height !== Math.round(height * ratio)) { canvas.width = Math.round(width * ratio); canvas.height = Math.round(height * ratio); }
    const c = canvas.getContext('2d')!;
    c.setTransform(ratio, 0, 0, ratio, 0, 0);
    c.clearRect(0, 0, width, height);
    const scale = Math.min(width, height) * 0.36;
    const at = (p: Vector): [number, number] => [width / 2 + dot(p, RIGHT) * scale, height / 2 - dot(p, UP) * scale];
    const path = (points: Vector[], close = false) => { c.beginPath(); for (const p of points) c.lineTo(...at(p)); if (close) c.closePath(); };
    c.lineWidth = 1;
    c.strokeStyle = '#263041';
    path(Array.from({ length: 48 }, (_, i) => [Math.cos(i * Math.PI / 24), Math.sin(i * Math.PI / 24), -0.75]), true);
    c.stroke();
    c.font = '600 12px system-ui, sans-serif';
    c.textAlign = 'center';
    c.textBaseline = 'middle';
    if (!latest) {
      c.fillStyle = '#667286';
      c.fillText(tr('no orientation'), width / 2, height / 2);
      return;
    }
    const axes = axesOf(latest);
    const half = box.map((size) => size / 2);
    const point = (x: number, y: number, z: number) => [0, 1, 2].map((i) => axes[0][i] * x * half[0] + axes[1][i] * y * half[1] + axes[2][i] * z * half[2]);
    const drawAxis = (i: number) => {
      const { color } = axisLines()[i];
      const from = axes[i].map((v) => v * half[i]), to = axes[i].map((v) => v * (half[i] + 0.4)), label = axes[i].map((v) => v * (half[i] + 0.66));
      c.lineWidth = 3;
      c.lineCap = 'round';
      c.strokeStyle = color;
      path([from, to]);
      c.stroke();
      c.fillStyle = '#cdd6e4';
      c.fillText(ENDS[i][1], ...at(label));
    };
    const drawOther = (i: number) => {  // - 쪽 끝의 글
      const text = ENDS[i][0];
      if (!text) return;
      c.fillStyle = '#8e9bb0';
      c.fillText(text, ...at(axes[i].map((v) => -v * (half[i] + 0.2))));
    };
    for (let i = 0; i < 3; ++i) (dot(axes[i], BACK) < 0 ? drawAxis : drawOther)(i);  // 상자 뒤에 있는 끝부터
    c.lineWidth = 1.5;
    c.lineJoin = 'round';
    for (let i = 0; i < 3; ++i) for (const side of [-1, 1]) {
      if (dot(axes[i], BACK) * side <= 0) continue;  // 눈에 보이는 면만 (볼록해서 순서가 없다)
      const face = [[-1, -1], [1, -1], [1, 1], [-1, 1]].map(([u, v]) => { const p = [0, 0, 0]; p[i] = side; p[(i + 1) % 3] = u; p[(i + 2) % 3] = v; return point(p[0], p[1], p[2]); });
      path(face, true);
      c.fillStyle = i === 2 && side === 1 ? '#2c4a6e' : '#1a2230';
      c.strokeStyle = '#8e9bb0';
      c.fill();
      c.stroke();
      if (i !== 2) continue;
      const right = axes[0].map((v) => v * side), up = axes[1], [x, y] = at(point(0, -0.5, side));  // 뒷면은 뒤에서 보므로 좌우가 바뀐다
      c.save();
      c.transform(dot(right, RIGHT), -dot(right, UP), -dot(up, RIGHT), dot(up, UP), x, y);  // 글을 면 위에 눕힌다
      c.fillStyle = '#cdd6e4';
      c.fillText(side === 1 ? tr('front') : tr('back'), 0, 0);
      c.restore();
    }
    for (let i = 0; i < 3; ++i) (dot(axes[i], BACK) >= 0 ? drawAxis : drawOther)(i);
  };
  setInterval(() => { if (dirty && canvas.offsetParent !== null) { dirty = false; requestAnimationFrame(draw); } }, 50);
  new ResizeObserver(() => { dirty = true; }).observe(canvas);
  return { element: canvas, set(quaternion: Quaternion | null) { if (quaternion || latest) dirty = true; latest = quaternion; } };
}
