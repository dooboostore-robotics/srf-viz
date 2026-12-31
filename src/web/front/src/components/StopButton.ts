import { createElement } from '@dooboostore/simple-web-component';
import type { EStopService } from '../services/EStopService.ts';
import { say, type Said } from '../utils/i18n.ts';

const TICK_MS = 100, HOLD_TICKS = 10;  // a second, the same in the style sheet. Counted, not timed: a page that stood still for a second was not held
const SLIP_PX = 12;  // a finger in a hurry slides
const ICONS = {
  e_pause: '<svg viewBox="0 0 16 16" aria-hidden="true"><rect x="4" y="3" width="3" height="10" rx="1"/><rect x="9" y="3" width="3" height="10" rx="1"/></svg>',
  e_stop: '<svg viewBox="0 0 16 16" aria-hidden="true"><path d="M5.3 1.8h5.4l3.5 3.5v5.4l-3.5 3.5H5.3l-3.5-3.5V5.3z"/></svg>',
};

export namespace StopButton {
  /** reset: held for a second. Without it a long press is a press */
  export interface On { press(): void; reset?(): void }
}

/**
 * An E-STOP or E-PAUSE button, for one App (EStop) or for all of them (EStopAll). Whose button it is stays from the press to the release, wherever the page moves it meanwhile.
 * In doubt the stop goes out and the reset does not: when the press is broken off (another window, a hidden tab, a menu that closes, a call on the phone) it counts as pressed. Only sliding away takes it back.
 */
export class StopButton {
  readonly element: HTMLButtonElement;
  private finger: number | null = null;  // the pointer that is on it
  private box = new DOMRect();  // where it was when it was pressed
  private inside = false;
  private timer = 0;
  private done = false;  // the click that follows belongs to a press that has been dealt with

  /** without on: nothing to press */
  constructor(kind: EStopService.Kind, text: Said, private readonly on?: StopButton.On) {
    this.element = createElement<HTMLButtonElement>(window, 'button', { attrs: { type: 'button', class: `stop-toggle ${kind}` }, property: { innerHTML: ICONS[kind], disabled: !on } });
    this.element.append(say(createElement<HTMLSpanElement>(window, 'span'), text));
    if (!on) return;
    this.element.addEventListener('pointerdown', (event) => this.down(event));
    this.element.addEventListener('pointermove', (event) => this.move(event));
    this.element.addEventListener('pointerup', (event) => this.up(event));
    this.element.addEventListener('pointercancel', ({ pointerId }) => { if (pointerId === this.finger) this.breakOff(); });
    this.element.addEventListener('click', ({ detail }) => this.click(detail));
  }

  /** the press ends without a release */
  readonly breakOff = () => {
    if (this.finger === null) return;
    this.end();
    if (this.inside) this.on!.press();
  };

  private down(event: PointerEvent) {
    if (event.button !== 0) return;
    this.breakOff();  // its release never came
    this.done = false;
    this.finger = event.pointerId;
    this.box = this.element.getBoundingClientRect();
    this.inside = true;
    try { this.element.setPointerCapture(event.pointerId); } catch { /* made by a script */ }
    window.addEventListener('blur', this.breakOff);
    document.addEventListener('visibilitychange', this.breakOff);
    if (!this.on!.reset) return;
    this.element.classList.add('held');
    let ticks = 0;
    this.timer = window.setInterval(() => {
      if (++ticks < HOLD_TICKS) return;
      this.end();
      this.on!.reset!();
    }, TICK_MS);
  }

  private move({ pointerId, clientX: x, clientY: y }: PointerEvent) {
    if (pointerId !== this.finger) return;
    const { left, right, top, bottom } = this.box;
    this.inside = x > left - SLIP_PX && x < right + SLIP_PX && y > top - SLIP_PX && y < bottom + SLIP_PX;
    if (!this.inside) this.stopHolding();
  }

  private up(event: PointerEvent) {
    if (event.pointerId !== this.finger) return;
    this.move(event);
    this.breakOff();
  }

  /** detail 0: a key or click(). Else a click without a press before it, as some screen readers do */
  private click(detail: number) {
    if (detail === 0 || !this.done) this.on!.press();
    else this.done = false;
  }

  private end() {
    this.finger = null;
    this.done = true;
    this.stopHolding();
    window.removeEventListener('blur', this.breakOff);
    document.removeEventListener('visibilitychange', this.breakOff);
  }

  private stopHolding() {
    window.clearInterval(this.timer);
    this.element.classList.remove('held');
  }
}
