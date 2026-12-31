// The shapes of a URDF with lines and faces of a 2D context, for the eye that is given: the 3D view (Painter3d) and the 3D canvas of a tab (Scene3d)
import type { RobotModelService } from '../services/RobotModelService.ts';
import { mat4Apply } from './mat4.ts';
import type { Part } from './mesh3d.ts';
import type { Point } from './pose.ts';
import type { Projected } from './scene3d.ts';

type Place = (point: Point) => Point;
const LIGHT = [0.35, -0.45, 0.82], LINE = '#b8c2d2';
const BOX_EDGES = [[0, 1], [0, 2], [0, 4], [1, 3], [1, 5], [2, 3], [2, 6], [3, 7], [4, 5], [4, 6], [5, 7], [6, 7]];
const all = (points: (Projected | null)[]): points is Projected[] => points.every(Boolean);

export class ShapePainter {
  // written out: node reads this file in a test, and it takes no `private` in a constructor
  private readonly context: CanvasRenderingContext2D;
  private readonly project: (point: Point) => Projected | null;

  /** project: where a point is on the canvas, null = not in front of the eye */
  constructor(context: CanvasRenderingContext2D, project: (point: Point) => Projected | null) {
    this.context = context;
    this.project = project;
  }

  /** place: where the frame of the shape stands. fill: the upper face of a box or a cylinder */
  primitive(primitive: RobotModelService.Primitive, fill: string, place: Place = (point) => point): void {
    const { context } = this, at = (point: Point) => this.project(place(point));
    context.strokeStyle = LINE;
    context.lineWidth = 1;
    context.fillStyle = fill;
    if (primitive.type === 'box') {
      const corners = primitive.corners.map(at);
      if (!all(corners)) return;
      this.lines(BOX_EDGES.map(([a, b]) => [corners[a], corners[b]]));
      // 8개 코너를 그대로 채우면 자기교차 다각형이 된다. 위쪽 면(1,3,7,5)만 채운다.
      this.face([1, 3, 7, 5].map((index) => corners[index]));
    } else if (primitive.type === 'cylinder') {
      const ring = (z: number) => Array.from({ length: 14 }, (_, i) => {
        const angle = (i / 14) * Math.PI * 2;
        return at(mat4Apply(primitive.transform, [Math.cos(angle) * primitive.radius, Math.sin(angle) * primitive.radius, z]));
      });
      const top = ring(primitive.length / 2), bottom = ring(-primitive.length / 2);
      if (!all(top) || !all(bottom)) return;
      this.lines(top.flatMap((point, i) => [[point, top[(i + 1) % 14]], [bottom[i], bottom[(i + 1) % 14]], [point, bottom[i]]]));
      this.face(top);
    } else {
      const [x, y, z] = primitive.center, center = at(primitive.center), edge = at([x + primitive.radius, y, z]);
      if (!center) return;
      context.beginPath();
      context.arc(center.x, center.y, Math.max(1, edge ? Math.hypot(edge.x - center.x, edge.y - center.y) : 2), 0, Math.PI * 2);
      context.stroke();
    }
  }

  /** WebGL 이 없을 때 (mesh3d.ts 의 drawParts 가 false): 성긴 메시의 면을 먼 것부터 채운다 */
  parts(items: readonly Part[], { color, alpha = 1 }: { color?: readonly number[] | null; alpha?: number } = {}, place: Place = (point) => point): void {
    const { context } = this, faces: { depth: number; style: string; points: Projected[] }[] = [];
    for (const item of items) for (const triangle of item.triangles) {
      const [a, b, c] = triangle.map((vertex) => place(mat4Apply(item.transform, vertex))), points = [a, b, c].map(this.project);
      if (!all(points)) continue;
      const [p, q, r] = points;
      if (Math.abs((q.x - p.x) * (r.y - p.y) - (r.x - p.x) * (q.y - p.y)) < 0.08) continue;
      const ux = b[0] - a[0], uy = b[1] - a[1], uz = b[2] - a[2], vx = c[0] - a[0], vy = c[1] - a[1], vz = c[2] - a[2];
      const nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx, length = Math.hypot(nx, ny, nz) || 1;
      const shade = 0.5 + 0.5 * Math.min(1, Math.abs((nx * LIGHT[0] + ny * LIGHT[1] + nz * LIGHT[2]) / length));
      const [red, green, blue] = (color || item.color || [185, 195, 210]).map((channel) => Math.round(channel * shade));
      faces.push({ depth: (p.depth + q.depth + r.depth) / 3, style: `rgba(${red},${green},${blue},${alpha})`, points });
    }
    faces.sort((a, b) => b.depth - a.depth);
    context.lineJoin = 'round';
    for (const { style, points } of faces) {
      context.fillStyle = style;
      this.face(points);
    }
  }

  private lines(pairs: Projected[][]) {
    const { context } = this;
    context.beginPath();
    for (const [a, b] of pairs) context.moveTo(a.x, a.y), context.lineTo(b.x, b.y);
    context.stroke();
  }

  private face([first, ...rest]: Projected[]) {
    const { context } = this;
    context.beginPath();
    context.moveTo(first.x, first.y);
    for (const point of rest) context.lineTo(point.x, point.y);
    context.closePath();
    context.fill();
  }
}
