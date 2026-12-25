// <srf-attitude>: how a phone is held now: a box with its x, y and z axes and a circle on the floor. The side of the screen is the front, right and top are
// as one looks at the screen. The same picture as qt/attitude_view.hpp of Qt. In a plugin:
//   const phone = document.createElement('srf-attitude');
//   phone.box = [0.5, 1, 0.07];   // width (x), height (y) and depth (z) to each other. The face at +z is bright: the screen of a phone
//   parent.append(phone);
//   phone.set({ x, y, z, w });   phone.set(null);   // null = no orientation
import { elementDefine, onConnectedBody, query, resizeObserver, setInterval, subscribeSwcAppMessageBehaviorConnectedDone, swcAppMessage, type SwcAppMessage } from '@dooboostore/simple-web-component';
import type { Quaternion } from '../utils/messages.ts';
import { axisLines } from '../utils/time_chart.ts';
import { LANG_CHANGED, type Lang } from '../VizAppBody.ts';

const A = -0.55, E = 0.4;  // the eye: from the side, from above (rad)
type Vector = readonly number[];  // x y z
const RIGHT = [Math.cos(A), Math.sin(A), 0], UP = [-Math.sin(A) * Math.sin(E), Math.cos(A) * Math.sin(E), Math.cos(E)];
const BACK = [Math.sin(A) * Math.cos(E), -Math.cos(A) * Math.cos(E), Math.sin(E)];  // scene → eye
const ENDS: readonly [string | null, string][] = [['left', 'x right'], ['bottom', 'y top'], [null, 'z']];  // written at the - and + end of an axis. front and back stand on the faces
const dot = (a: Vector, b: Vector) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];

/** the three columns of the rotation: the axes of the device seen from outside */
function axesOf({ x, y, z, w }: Quaternion): number[][] {
  return [[1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w)],
    [2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w)],
    [2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y)]];
}

export interface Attitude extends HTMLElement {
  box: Vector;
  set(quaternion: Quaternion | null): void;
}

export default (w: Window) => {
  const tagName = 'srf-attitude';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class AttitudeImpl extends w.HTMLElement implements Attitude {
    box: Vector = [1, 1, 1];
    private latest: Quaternion | null = null;
    private dirty = true;
    private now: Lang = 'en';
    @query('canvas') private canvas!: HTMLCanvasElement | null;

    @onConnectedBody
    render() {
      return `
        <style>srf-attitude, srf-attitude > canvas { display: block; width: 100%; height: 100%; }</style>
        <canvas role="img"></canvas>
      `;
    }

    @subscribeSwcAppMessageBehaviorConnectedDone(LANG_CHANGED)
    onLang(@swcAppMessage { data = 'en' }: SwcAppMessage<Lang>) {
      this.now = data;
      this.canvas!.setAttribute('aria-label', data === 'ko' ? '장치의 지금 자세' : 'Attitude of the device');
      this.dirty = true;
    }

    set(quaternion: Quaternion | null) {
      if (quaternion || this.latest) this.dirty = true;
      this.latest = quaternion;
    }

    @resizeObserver
    onResize() { this.dirty = true; }

    @setInterval(50)
    onTime() {
      if (!this.dirty || this.offsetParent === null) return;
      this.dirty = false;
      w.requestAnimationFrame(() => this.draw());
    }

    private draw() {
      const canvas = this.canvas!, width = canvas.clientWidth, height = canvas.clientHeight, ratio = w.devicePixelRatio || 1;
      if (canvas.width !== Math.round(width * ratio) || canvas.height !== Math.round(height * ratio)) { canvas.width = Math.round(width * ratio); canvas.height = Math.round(height * ratio); }
      const c = canvas.getContext('2d')!, ko = this.now === 'ko', { latest } = this;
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
        c.fillText(ko ? '방향 값 없음' : 'no orientation', width / 2, height / 2);
        return;
      }
      const axes = axesOf(latest);
      const half = this.box.map((size) => size / 2);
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
      const drawOther = (i: number) => {  // the text at the - end
        const text = ENDS[i][0];
        if (!text) return;
        c.fillStyle = '#8e9bb0';
        c.fillText(text, ...at(axes[i].map((v) => -v * (half[i] + 0.2))));
      };
      for (let i = 0; i < 3; ++i) (dot(axes[i], BACK) < 0 ? drawAxis : drawOther)(i);  // the ends behind the box first
      c.lineWidth = 1.5;
      c.lineJoin = 'round';
      for (let i = 0; i < 3; ++i) for (const side of [-1, 1]) {
        if (dot(axes[i], BACK) * side <= 0) continue;  // only the faces that are seen (convex: no order)
        const face = [[-1, -1], [1, -1], [1, 1], [-1, 1]].map(([u, v]) => { const p = [0, 0, 0]; p[i] = side; p[(i + 1) % 3] = u; p[(i + 2) % 3] = v; return point(p[0], p[1], p[2]); });
        path(face, true);
        c.fillStyle = i === 2 && side === 1 ? '#2c4a6e' : '#1a2230';
        c.strokeStyle = '#8e9bb0';
        c.fill();
        c.stroke();
        if (i !== 2) continue;
        const right = axes[0].map((v) => v * side), up = axes[1], [x, y] = at(point(0, -0.5, side));  // the back is seen from behind: left and right change places
        c.save();
        c.transform(dot(right, RIGHT), -dot(right, UP), -dot(up, RIGHT), dot(up, UP), x, y);  // the text lies on the face
        c.fillStyle = '#cdd6e4';
        c.fillText(side === 1 ? (ko ? '앞' : 'front') : (ko ? '뒤' : 'back'), 0, 0);
        c.restore();
      }
      for (let i = 0; i < 3; ++i) (dot(axes[i], BACK) >= 0 ? drawAxis : drawOther)(i);
    }
  }

  return tagName;
};
