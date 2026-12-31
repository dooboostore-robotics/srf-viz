// A 3D scene of a tab on a canvas of its own: the eye, the floor and the shapes of the URDF. What stands around them is drawn by the tab that owns it
import { drawParts, type Part } from './mesh3d.ts';
import { clamp } from '../utils/math.ts';
import type { Point } from './pose.ts';

export type Projected = { x: number; y: number; depth: number };
export type Camera = { yaw: number; pitch: number; distance: number; tx: number; ty: number; tz: number };

export class Scene3d {
  readonly canvas = document.createElement('canvas');
  readonly context = this.canvas.getContext('2d')!;

  constructor(readonly camera: Camera) {
    Object.assign(this.canvas.style, { width: '100%', height: '100%', display: 'block', touchAction: 'none' });
    this.canvas.addEventListener('contextmenu', (event) => event.preventDefault());
    this.canvas.addEventListener('wheel', (event) => {
      event.preventDefault();
      camera.distance = clamp(camera.distance * (event.deltaY < 0 ? 0.9 : 1.1), 0.35, 5);
    }, { passive: false });
  }

  /** where a pointer is on the canvas */
  inside(event: PointerEvent) {
    const rect = this.canvas.getBoundingClientRect();
    return [event.clientX - rect.left, event.clientY - rect.top] as const;
  }

  project(point: Point): Projected | null {
    const { canvas, camera } = this;
    const width = canvas.clientWidth, height = canvas.clientHeight, dx = point[0] - camera.tx, dy = point[1] - camera.ty, dz = point[2] - camera.tz;
    const cy = Math.cos(camera.yaw), sy = Math.sin(camera.yaw), cp = Math.cos(camera.pitch), sp = Math.sin(camera.pitch), ry = cy * dy - sy * dx;
    const depth = ry * sp - dz * cp + camera.distance;
    if (depth <= 0.05) return null;
    const scale = Math.min(width, height) * 0.95 / depth;  // as the 3D view and mesh3d.ts
    return { x: width / 2 + (cy * dx + sy * dy) * scale, y: height * 0.56 - (ry * cp + dz * sp) * scale, depth };
  }

  /** what is right, up and away on the screen, in the frame of the robot */
  axes() {
    const { yaw, pitch } = this.camera, cy = Math.cos(yaw), sy = Math.sin(yaw), cp = Math.cos(pitch), sp = Math.sin(pitch);
    return { right: [cy, sy, 0], up: [-sy * cp, cy * cp, sp], away: [-sy * sp, cy * sp, -cp] };
  }

  metresPerPixel(depth: number) { return depth / (Math.min(this.canvas.clientWidth, this.canvas.clientHeight) * 0.95); }

  /** the pointer dragged the empty space by so many pixels: look around, or shift */
  look(dx: number, dy: number, shift: boolean) {
    const { camera } = this;
    if (shift) {
      const { right, up } = this.axes(), size = this.metresPerPixel(camera.distance);
      camera.tx += (-dx * right[0] + dy * up[0]) * size;
      camera.ty += (-dx * right[1] + dy * up[1]) * size;
      camera.tz += (-dx * right[2] + dy * up[2]) * size;
    } else {
      camera.yaw -= dx * 0.008;
      camera.pitch = clamp(camera.pitch - dy * 0.008, 0.12, 1.55);
    }
  }

  /** for a tab with nothing to grab: the pointer only looks around */
  lookOnly() {
    const { canvas } = this;
    let held: { pointer: number; shift: boolean; x: number; y: number } | null = null;
    canvas.addEventListener('pointerdown', (event) => {
      if (held) return;
      const [x, y] = this.inside(event);
      held = { pointer: event.pointerId, shift: event.button === 2 || event.shiftKey, x, y };
      canvas.setPointerCapture(event.pointerId);
    });
    canvas.addEventListener('pointermove', (event) => {
      if (held?.pointer !== event.pointerId) return;
      const [x, y] = this.inside(event);
      this.look(x - held.x, y - held.y, held.shift);
      [held.x, held.y] = [x, y];
    });
    for (const end of ['pointerup', 'pointercancel'] as const) canvas.addEventListener(end, (event) => { if (held?.pointer === event.pointerId) held = null; });
  }

  line(points: (Projected | null)[], color: string, width: number) {
    const { context } = this;
    context.strokeStyle = color, context.lineWidth = width;
    context.beginPath();
    for (const point of points) if (point) context.lineTo(point.x, point.y);
    context.stroke();
  }

  /** an empty canvas with the floor on it, cell: m. false: it is not to be seen */
  begin(cell = 0.25): boolean {
    const { canvas, context } = this, width = canvas.clientWidth, height = canvas.clientHeight, ratio = window.devicePixelRatio || 1;
    if (!width || !height) return false;
    if (canvas.width !== Math.floor(width * ratio) || canvas.height !== Math.floor(height * ratio)) [canvas.width, canvas.height] = [Math.floor(width * ratio), Math.floor(height * ratio)];
    context.setTransform(ratio, 0, 0, ratio, 0, 0);
    context.clearRect(0, 0, width, height);
    const end = 4 * cell;
    for (let at = -end; at < end + cell / 2; at += cell) for (const [a, b] of [[[at, -end, 0], [at, end, 0]], [[-end, at, 0], [end, at, 0]]]) this.line([this.project(a), this.project(b)], '#1a2431', 1);
    return true;
  }

  parts(items: Part[], look?: { color: number[]; alpha: number }) {
    drawParts(this.context, items, { camera: this.camera, width: this.canvas.clientWidth, height: this.canvas.clientHeight }, look);
  }
}
