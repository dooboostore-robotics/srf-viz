// Shapes on the 3D view with lines and faces of a 2D context (the meshes go to WebGL when there is one). Where it looks from is the camera's
import type { OrbitCamera } from '../models/OrbitCamera.ts';
import { Urdf } from '../models/Urdf.ts';
import type { DrawingService } from '../services/DrawingService.ts';
import type { RobotModelService } from '../services/RobotModelService.ts';
import { yawOf, type Flat } from '../utils/geometry.ts';
import type { GridImage, OccupancyGrid } from './GridImage.ts';
import { drawParts, type Part } from './mesh3d.ts';
import type { Point } from './pose.ts';
import { ShapePainter } from './ShapePainter.ts';

interface Spot { x: number; y: number }
const standing = ({ x, y, z = 0, yaw }: Flat) => {
  const c = Math.cos(yaw), s = Math.sin(yaw);
  return (point: Point) => [x + c * point[0] - s * point[1], y + s * point[0] + c * point[1], z + point[2]];
};

export class Painter3d {
  private readonly shapes: ShapePainter;

  constructor(private readonly context: CanvasRenderingContext2D, private readonly camera: OrbitCamera, private readonly drawing: DrawingService) {
    this.shapes = new ShapePainter(context, ([x, y, z]) => camera.project(x, y, z));
  }

  floor(): void {
    const { context } = this;
    context.lineWidth = 1;
    const extent = 5;
    for (let i = -extent; i <= extent; ++i) {
      const a = this.camera.project(i, -extent, 0);
      const b = this.camera.project(i, extent, 0);
      const c = this.camera.project(-extent, i, 0);
      const d = this.camera.project(extent, i, 0);
      context.strokeStyle = i === 0 ? '#2a3850' : '#141c27';
      if (a && b) {
        context.beginPath();
        context.moveTo(a.x, a.y);
        context.lineTo(b.x, b.y);
        context.stroke();
      }
      if (c && d) {
        context.beginPath();
        context.moveTo(c.x, c.y);
        context.lineTo(d.x, d.y);
        context.stroke();
      }
    }
  }

  box(cx: number, cy: number, yaw: number, width: number, length: number, height: number, color: string): void {
    const { context } = this;
    const c = Math.cos(yaw);
    const s = Math.sin(yaw);
    const corners = [
      [-width / 2, -length / 2], [width / 2, -length / 2],
      [width / 2, length / 2], [-width / 2, length / 2],
    ];
    const bottom = corners.map(([x, y]) => this.camera.project(cx + c * x - s * y, cy + s * x + c * y, 0));
    const top = corners.map(([x, y]) => this.camera.project(cx + c * x - s * y, cy + s * x + c * y, height));
    context.strokeStyle = color;
    context.lineWidth = 1.5;
    for (let i = 0; i < 4; ++i) {
      const a = bottom[i];
      const b = bottom[(i + 1) % 4];
      const t = top[i];
      if (a && b) {
        context.beginPath(); context.moveTo(a.x, a.y); context.lineTo(b.x, b.y); context.stroke();
      }
      if (a && t) {
        context.beginPath(); context.moveTo(a.x, a.y); context.lineTo(t.x, t.y); context.stroke();
      }
    }
    context.fillStyle = 'rgba(160, 180, 200, 0.18)';
    context.beginPath();
    let started = false;
    for (const point of top) {
      if (!point) continue;
      if (!started) { context.moveTo(point.x, point.y); started = true; }
      else context.lineTo(point.x, point.y);
    }
    if (started) {
      context.closePath();
      context.fill();
    }
  }

  primitive(primitive: RobotModelService.Primitive, transform: Flat): void {
    const arm = primitive.type === 'box' && Urdf.isArmLink(primitive.name);
    this.shapes.primitive(primitive, arm ? 'rgba(150, 165, 185, 1.0)' : 'rgba(190, 170, 110, 1.0)', standing(transform));  // 3D는 불투명
  }

  mesh(items: Part[], transform: Flat, options: { color?: readonly number[] | null; alpha?: number } = {}): void {
    if (drawParts(this.context, items, { camera: this.camera, width: this.camera.width, height: this.camera.height }, { ...options, frame: transform })) return;
    this.shapes.parts(items, options, standing(transform));
  }

  // 3D 바닥에 occupancy grid/costmap을 그린다. 타일을 두 개의 삼각형으로
  // 나눠 각 삼각형에 정확한 affine 변환을 적용한다. 기존에는 타일 하나를
  // 평행사변형으로 근사해서 회전 시 타일이 벌어지거나 사라졌다.
  private tile(image: CanvasImageSource, sx: number, sy: number, sw: number, sh: number, source: Spot[], dest: Spot[], ratio: number): void {
    const { context } = this;
    const [s0, s1, s2] = source;
    const [d0, d1, d2] = dest;
    const den = (s1.x - s0.x) * (s2.y - s0.y) - (s2.x - s0.x) * (s1.y - s0.y);
    if (Math.abs(den) < 1e-6) return;
    const a = ((d1.x - d0.x) * (s2.y - s0.y) - (d2.x - d0.x) * (s1.y - s0.y)) / den;
    const b = ((d1.y - d0.y) * (s2.y - s0.y) - (d2.y - d0.y) * (s1.y - s0.y)) / den;
    const c = ((d2.x - d0.x) * (s1.x - s0.x) - (d1.x - d0.x) * (s2.x - s0.x)) / den;
    const d = ((d2.y - d0.y) * (s1.x - s0.x) - (d1.y - d0.y) * (s2.x - s0.x)) / den;
    const e = d0.x - a * s0.x - c * s0.y;
    const f = d0.y - b * s0.x - d * s0.y;

    // 인접 타일과 0.8px 겹쳐 anti-aliasing/반올림으로 생기는 검은 틈을 가린다.
    const cx = (d0.x + d1.x + d2.x) / 3;
    const cy = (d0.y + d1.y + d2.y) / 3;
    const grow = (point: Spot) => {
      const dx = point.x - cx;
      const dy = point.y - cy;
      const length = Math.hypot(dx, dy) || 1;
      return { x: point.x + dx / length * 0.8, y: point.y + dy / length * 0.8 };
    };
    const g0 = grow(d0);
    const g1 = grow(d1);
    const g2 = grow(d2);

    context.save();
    context.beginPath();
    context.moveTo(g0.x, g0.y);
    context.lineTo(g1.x, g1.y);
    context.lineTo(g2.x, g2.y);
    context.closePath();
    context.clip();
    context.setTransform(a * ratio, b * ratio, c * ratio, d * ratio,
                           e * ratio, f * ratio);
    context.drawImage(image, sx, sy, sw, sh, sx, sy, sw, sh);
    context.restore();
  }

  grid(message: string | OccupancyGrid, builder: GridImage, alpha: number): void {
    const { context } = this;
    const grid = typeof message === 'string' ? this.drawing.state().last(8, message) : message;
    if (!grid || !grid.width || !grid.height || !grid.resolution) return;
    const frame = this.drawing.state().frameTransform(grid.header.frame);
    if (!frame) return;
    const image = builder(grid);
    if (!image) return;
    const res = grid.resolution;
    const c0 = Math.cos(frame.yaw);
    const s0 = Math.sin(frame.yaw);
    const gx = frame.x + c0 * grid.origin.position.x - s0 * grid.origin.position.y;
    const gy = frame.y + s0 * grid.origin.position.x + c0 * grid.origin.position.y;
    const yaw = frame.yaw + yawOf(grid.origin.orientation);
    const cy = Math.cos(yaw);
    const sy = Math.sin(yaw);
    const world = (px: number, py: number) => {
      const wx = px * res;
      const wy = py * res;
      return { x: gx + cy * wx - sy * wy, y: gy + sy * wx + cy * wy };
    };
    const tiles = 24;
    const ratio = window.devicePixelRatio || 1;
    context.save();
    context.globalAlpha = alpha;
    context.imageSmoothingEnabled = false;
    for (let ty = 0; ty < tiles; ++ty) {
      const py0 = Math.floor(ty * grid.height / tiles);
      const py1 = Math.floor((ty + 1) * grid.height / tiles);
      const sh = py1 - py0;
      if (sh <= 0) continue;
      for (let tx = 0; tx < tiles; ++tx) {
        const px0 = Math.floor(tx * grid.width / tiles);
        const px1 = Math.floor((tx + 1) * grid.width / tiles);
        const sw = px1 - px0;
        if (sw <= 0) continue;
        const a = world(px0, py0);
        const b = world(px1, py0);
        const c = world(px0, py1);
        const d = world(px1, py1);
        const p0 = this.camera.project(a.x, a.y, 0.008);
        const p1 = this.camera.project(b.x, b.y, 0.008);
        const p2 = this.camera.project(c.x, c.y, 0.008);
        const p3 = this.camera.project(d.x, d.y, 0.008);
        if (!p0 || !p1 || !p2 || !p3) continue;
        // 카메라 바로 앞을 스치는 타일은 원근이 폭발하므로 건너뛴다.
        if (Math.min(p0.depth, p1.depth, p2.depth, p3.depth) < 0.12) continue;
        const s00 = { x: px0, y: py0 };
        const s10 = { x: px1, y: py0 };
        const s01 = { x: px0, y: py1 };
        const s11 = { x: px1, y: py1 };
        this.tile(image, px0, py0, sw, sh, [s00, s10, s01], [p0, p1, p2], ratio);
        this.tile(image, px0, py0, sw, sh, [s10, s11, s01], [p1, p3, p2], ratio);
      }
    }
    context.restore();
  }
}
