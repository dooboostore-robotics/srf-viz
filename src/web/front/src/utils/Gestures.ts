// 그림 위를 누르고 끄는 것: 손가락 하나는 도구나 화면 끌기, 둘은 벌리고 옮기기. 무엇을 할지는 화면 (on) 이 정한다. 도구가 받던 중에 둘째 손가락이 닿거나, 끊기거나, 화면이 안 보이게 되면 (letGo) 도구는 취소된다 (놓기로 끝나면 목표가 나간다)
export namespace Gestures {
  interface Spot { x: number; y: number }
  /** 이 누르기를 가져간 것 */
  export interface Grab { move(event: PointerEvent): void; up(event: PointerEvent): void; cancel(): void }
  export interface Screen {
    /** 왼쪽을 눌렀다: 가져갈 것. 'done' = 누른 것으로 끝났다. null = 화면을 끈다 */
    grab(event: PointerEvent): Grab | 'done' | null;
    /** 화면을 끈 만큼. from = 누를 때의 것 (오른쪽 단추인가, Shift 인가) */
    drag(dx: number, dy: number, from: PointerEvent): void;
    /** 두 손가락이 ratio 배로 벌어졌고, 그 가운데 (창의 자리) 가 (dx, dy) 만큼 옮겨 왔다 */
    pinch(ratio: number, middle: Spot, dx: number, dy: number): void;
    /** 지나간다 (누르고 있든 아니든). 두 손가락일 때는 아니다 */
    hover?(event: PointerEvent): void;
  }
}

export class Gestures {
  private readonly fingers = new Map<number, { x: number; y: number }>();
  private grab: Gestures.Grab | null = null;
  private from: PointerEvent | null = null;  // 화면을 끄는 중이다
  private last = { x: 0, y: 0 };
  private two: { distance: number; x: number; y: number } | null = null;

  constructor(private readonly canvas: HTMLCanvasElement, private readonly on: Gestures.Screen) {
    canvas.addEventListener('pointerdown', (event) => this.down(event));
    canvas.addEventListener('pointermove', (event) => this.move(event));
    canvas.addEventListener('pointerup', (event) => this.up(event));
    canvas.addEventListener('pointercancel', (event) => this.cancel(event));
  }

  /** 도구가 이 누르기를 받고 있다 */
  grabbed() { return this.grab !== null; }

  /** 화면이 안 보이게 되었거나 창을 떠났다: 도구는 취소되고, 닿아 있던 손가락은 떼어도 아무 일이 없다 */
  letGo() {
    this.fingers.clear();
    this.two = null;
    this.drop();
  }

  private down(event: PointerEvent) {
    if (this.fingers.has(event.pointerId)) this.letGo();  // 떼는 것을 못 들었다 (메뉴가 가져갔다): 옛 누르기는 버린다
    this.fingers.set(event.pointerId, { x: event.clientX, y: event.clientY });
    try { this.canvas.setPointerCapture(event.pointerId); } catch { /* 합성 이벤트 */ }
    if (this.fingers.size > 2) return;
    if (this.fingers.size === 2) {
      this.two = this.measure();
      this.drop();
      event.preventDefault();
      return;
    }
    const taken = event.button === 0 ? this.on.grab(event) : null;
    if (taken === 'done') return;
    if (taken) {
      this.grab = taken;
      if (!this.fingers.has(event.pointerId)) this.drop();  // 누르자마자 다른 화면이 열렸다
      return;
    }
    this.from = event;
    this.last = { x: event.clientX, y: event.clientY };
  }

  private move(event: PointerEvent) {
    const known = this.fingers.has(event.pointerId);
    if (known) this.fingers.set(event.pointerId, { x: event.clientX, y: event.clientY });
    if (this.two && this.fingers.size >= 2) {
      const before = this.two, now = this.two = this.measure();
      this.on.pinch(before.distance > 1 && now.distance > 1 ? now.distance / before.distance : 1, now, now.x - before.x, now.y - before.y);
      event.preventDefault();
      return;
    }
    this.on.hover?.(event);
    if (!known) return;
    if (this.grab) return this.tell(() => this.grab!.move(event));
    if (!this.from) return;
    const { x, y } = this.last;
    this.last = { x: event.clientX, y: event.clientY };
    this.on.drag(event.clientX - x, event.clientY - y, this.from);
  }

  private up(event: PointerEvent) {
    if (!this.fingers.delete(event.pointerId)) return;
    if (this.fingers.size < 2) this.two = null;
    this.from = null;
    const { grab } = this;
    this.grab = null;
    if (grab) this.tell(() => grab.up(event));
  }

  private cancel(event: PointerEvent) {
    if (!this.fingers.delete(event.pointerId)) return;
    if (this.fingers.size < 2) this.two = null;
    this.drop();
  }

  private drop() {
    const { grab } = this;
    this.from = this.grab = null;
    if (grab) this.tell(() => grab.cancel());
  }

  private tell(run: () => void) { try { run(); } catch (error) { console.error('tool', error); } }

  private measure() {
    const [a, b] = [...this.fingers.values()];
    return { distance: Math.hypot(a.x - b.x, a.y - b.y), x: (a.x + b.x) / 2, y: (a.y + b.y) / 2 };
  }
}
