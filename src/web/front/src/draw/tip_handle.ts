// The handle at the tip of an arm, like the interactive marker of RViz: a ball to drag it anywhere, arrows along the axes of the robot, rings about its own, and two fingers for how far the gripper opens.
// It holds nothing: the tab that owns it gives the pose and the grip, and gets the ones that the pointer makes of them
import { add, column, dot, moved, place, turned, type Matrix, type Point } from './pose.ts';
import type { Projected, Scene3d } from './scene3d.ts';

export type Part = { kind: 'free' } | { kind: 'along' | 'around'; axis: number } | { kind: 'finger'; side: 1 | -1 };
/** m. open: how far each finger is from where they meet */
export interface Grip { open: number; least: number; most: number; label: string }
/** size: the length of an arrow, m. turns: the axes of the tip that this arm can turn it about. ahead: the axis of the tip away from the arm, across: the one the fingers move along */
export interface Hand { size: number; turns: readonly number[]; ahead: number; across: number }

const COLORS = ['#ff6b6b', '#54d18c', '#6aa9ff'], FINGER = '#ffb36b';
const HIT_PX = 12, TOUCH_PX = 22, BALL_PX = 13, FINGER_PX = 5;  // a finger on the glass is wider than a mouse

const unit = (axis: number) => [0, 1, 2].map((i) => (i === axis ? 1 : 0));

function toSegment(x: number, y: number, a: Projected, b: Projected) {
  const dx = b.x - a.x, dy = b.y - a.y, k = Math.max(0, Math.min(1, ((x - a.x) * dx + (y - a.y) * dy) / (dx * dx + dy * dy || 1)));
  return Math.hypot(x - a.x - k * dx, y - a.y - k * dy);
}

export class TipHandle {
  private scene: Scene3d;
  hand: Hand;

  constructor(scene: Scene3d, hand: Hand) { this.scene = scene, this.hand = hand; }

  /** the tip after the pointer went from one place to the other with this part of the handle */
  drag(pose: Matrix, part: Part, from: { x: number; y: number }, x: number, y: number): Matrix {
    const { scene } = this, at = scene.project(place(pose)), dx = x - from.x, dy = y - from.y;
    if (!at || part.kind === 'finger') return pose;
    if (part.kind === 'free') {
      const { right, up } = scene.axes(), size = scene.metresPerPixel(at.depth);
      return moved(pose, add(right.map((value) => value * dx * size), up, -dy * size));
    }
    if (part.kind === 'along') return moved(pose, unit(part.axis).map((value) => value * this.along(pose, unit(part.axis), dx, dy)));
    let angle = Math.atan2(y - at.y, x - at.x) - Math.atan2(from.y - at.y, from.x - at.x);
    angle = Math.atan2(Math.sin(angle), Math.cos(angle));
    return turned(pose, part.axis, dot(column(pose, part.axis), scene.axes().away) > 0 ? angle : -angle);
  }

  /** how far the gripper is open after the pointer moved one finger, m */
  open(pose: Matrix, { open, least, most }: Grip, side: 1 | -1, dx: number, dy: number) {
    return Math.max(least, Math.min(most, open + this.along(pose, column(pose, this.hand.across).map((value) => value * side), dx, dy)));
  }

  /** how deep the ball under this point lies, null = the ball is not there */
  ballAt(pose: Matrix, x: number, y: number, touch: boolean) {
    const at = this.scene.project(place(pose));
    return at && Math.hypot(x - at.x, y - at.y) <= (touch ? TOUCH_PX : BALL_PX) ? at.depth : null;
  }

  /** the nearest finger, arrow or ring to this point, and how far it is, px */
  nearest(pose: Matrix, grip: Grip | null, x: number, y: number, touch: boolean): { part: Part; far: number } | null {
    let best: { part: Part; far: number } | null = null, near = touch ? TOUCH_PX : HIT_PX;
    const look = (part: Part, points: (Projected | null)[], half = 0) => points.slice(1).forEach((b, i) => {
      const a = points[i], far = a && b ? toSegment(x, y, a, b) - half : Infinity;
      if (far < near) near = far, best = { part, far };
    });
    if (grip) for (const side of [1, -1] as const) look({ kind: 'finger', side }, this.finger(pose, grip, side), FINGER_PX);  // drawn over the rings, so it is taken before them
    for (const axis of [0, 1, 2]) look({ kind: 'along', axis }, this.arrow(pose, axis));
    for (const axis of this.hand.turns) look({ kind: 'around', axis }, this.ring(pose, axis));
    return best;
  }

  /** the part under this point: the ball first */
  pick(pose: Matrix, grip: Grip | null, x: number, y: number, touch: boolean): Part | null {
    return this.ballAt(pose, x, y, touch) !== null ? { kind: 'free' } : this.nearest(pose, grip, x, y, touch)?.part ?? null;
  }

  /** lit: the part that is held, or under the pointer. reached: false = the arm does not get there */
  draw(pose: Matrix, grip: Grip | null, lit: Part | null, label: string, reached = true) {
    const { scene } = this, { context } = scene, at = scene.project(place(pose));
    if (!at) return;
    const is = (kind: Part['kind'], which = 0) => lit?.kind === kind && (lit.kind === 'free' || (lit.kind === 'finger' ? lit.side : lit.axis) === which);
    for (const axis of this.hand.turns) scene.line(this.ring(pose, axis), COLORS[axis], is('around', axis) ? 5 : 2);
    for (const axis of [0, 1, 2]) {
      const [a, b] = this.arrow(pose, axis);
      if (!a || !b) continue;
      scene.line([a, b], COLORS[axis], is('along', axis) ? 6 : 3);
      this.head(a, b, COLORS[axis], 9);
    }
    context.beginPath();
    context.arc(at.x, at.y, is('free') ? BALL_PX : BALL_PX - 3, 0, 2 * Math.PI);
    context.fillStyle = reached ? '#ffdc5a' : '#ff6b6b';
    context.fill();
    const top = this.arrow(pose, 2)[1] ?? at;
    this.write(label, top.x + 10, top.y - 8, '#ffe178');
    if (!grip) return;
    context.lineCap = 'round';
    for (const side of [1, -1] as const) {
      const [a, b] = this.finger(pose, grip, side), middle = this.spot(pose, grip, side, 0.42, 0), out = this.spot(pose, grip, side, 0.42, 0.16);
      if (!a || !b) continue;
      scene.line([a, b], FINGER, is('finger', side) ? 11 : 8);
      if (middle && out) this.head(middle, out, FINGER, 7);
    }
    context.lineCap = 'butt';
    const end = this.spot(pose, grip, -1, 0.7, 0.1);
    if (end) this.write(grip.label, end.x + 8, end.y + 14, FINGER);
  }

  /** how far the pointer went along this direction at the tip, m */
  private along(pose: Matrix, direction: Point, dx: number, dy: number) {
    const { scene } = this, at = scene.project(place(pose)), end = scene.project(add(place(pose), direction, 0.05));
    if (!at || !end) return 0;
    const sx = (end.x - at.x) / 0.05, sy = (end.y - at.y) / 0.05, size = sx * sx + sy * sy;
    return size * scene.metresPerPixel(at.depth) ** 2 < 0.02 ? 0 : (dx * sx + dy * sy) / size;  // it points at the eye: the pointer says nothing about it
  }

  private arrow(pose: Matrix, axis: number) { return [0.2, 1].map((k) => this.scene.project(add(place(pose), unit(axis), k * this.hand.size))); }  // along the axes of the robot

  private ring(pose: Matrix, axis: number) {
    return Array.from({ length: 41 }, (_, i) => {
      const angle = i / 40 * 2 * Math.PI, radius = 0.64 * this.hand.size, u = column(pose, (axis + 1) % 3), v = column(pose, (axis + 2) % 3);
      return this.scene.project(add(add(place(pose), u, radius * Math.cos(angle)), v, radius * Math.sin(angle)));
    });
  }

  private finger(pose: Matrix, grip: Grip, side: 1 | -1) { return [0.25, 0.6].map((ahead) => this.spot(pose, grip, side, ahead, 0)); }

  /** beside a finger, in lengths of an arrow. A closed gripper has its two fingers a little apart, to take hold of one */
  private spot(pose: Matrix, grip: Grip, side: 1 | -1, ahead: number, out: number) {
    const { hand } = this;
    return this.scene.project(add(add(place(pose), column(pose, hand.ahead), ahead * hand.size), column(pose, hand.across), side * (grip.open + (0.12 + out) * hand.size)));
  }

  private head(a: Projected, b: Projected, color: string, size: number) {
    const { context } = this.scene, angle = Math.atan2(b.y - a.y, b.x - a.x);
    context.fillStyle = color;
    context.beginPath();
    for (const [forth, across] of [[size, 0], [-size * 0.55, size * 0.78], [-size * 0.55, -size * 0.78]]) context.lineTo(b.x + forth * Math.cos(angle) - across * Math.sin(angle), b.y + forth * Math.sin(angle) + across * Math.cos(angle));
    context.fill();
  }

  private write(text: string, x: number, y: number, color: string) {
    const { context } = this.scene;
    context.font = '600 12px system-ui';
    context.lineWidth = 3, context.strokeStyle = '#000b', context.fillStyle = color;
    context.strokeText(text, x, y), context.fillText(text, x, y);
  }
}
