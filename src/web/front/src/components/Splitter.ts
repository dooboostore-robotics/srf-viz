// <srf-viz-splitter data-side="left|right">: the handle between the columns. On a narrow screen the parts are above each other and it sets a height
import { elementDefine, eventPointercancel, eventPointerdown, eventPointermove, eventPointerup } from '@dooboostore/simple-web-component';
import { clamp } from '../utils/math.ts';

/** pane: what the handle sizes, by the style variable. grows: with the pointer or against it. share: the most of the window, between least and most */
interface Edge { pane: string; variable: string; grows: 1 | -1; min: number; least: number; most: number; share: number }
const WIDE: Record<string, Edge> = {
  left: { pane: '#left', variable: '--left-width', grows: 1, min: 140, least: 180, most: 560, share: 0.55 },
  right: { pane: '#right', variable: '--right-width', grows: -1, min: 220, least: 260, most: 700, share: 0.62 },
};
const NARROW: Record<string, Edge> = {
  left: { pane: '#right', variable: '--right-height', grows: 1, min: 120, least: 160, most: Infinity, share: 0.8 },
  right: { pane: '#stage', variable: '--stage-height', grows: 1, min: 160, least: 200, most: Infinity, share: 0.8 },
};

export default (w: Window) => {
  const tagName = 'srf-viz-splitter';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class Splitter extends w.HTMLElement {
    private drag: { edge: Edge; from: number; size: number; narrow: boolean } | null = null;

    @eventPointerdown
    onDown(event: PointerEvent) {
      if (event.button !== 0) return;
      event.preventDefault();
      const narrow = w.matchMedia('(max-width: 980px)').matches, edge = (narrow ? NARROW : WIDE)[this.dataset.side!], { width, height } = this.parentElement!.querySelector(edge.pane)!.getBoundingClientRect();
      this.drag = { edge, narrow, from: narrow ? event.clientY : event.clientX, size: narrow ? height : width };
      this.classList.add('dragging');
      w.document.body.style.userSelect = 'none';
      try { this.setPointerCapture(event.pointerId); } catch { /* made by a script */ }
    }

    @eventPointermove
    onMove(event: PointerEvent) {
      if (!this.drag) return;
      const { edge: { variable, grows, min, least, most, share }, from, size, narrow } = this.drag;
      const now = size + grows * ((narrow ? event.clientY : event.clientX) - from), room = share * (narrow ? w.innerHeight : w.innerWidth);
      w.document.documentElement.style.setProperty(variable, `${Math.round(clamp(now, min, Math.max(least, Math.min(most, room))))}px`);
    }

    @eventPointerup
    @eventPointercancel
    onUp() {
      if (!this.drag) return;
      this.drag = null;
      this.classList.remove('dragging');
      w.document.body.style.userSelect = '';
    }
  }

  return tagName;
};
