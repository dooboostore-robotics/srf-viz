// <srf-viz-time-chart>: lines over time, several cells on one time axis (the numbers: models/TimeChartModel.ts, Qt: qt/time_chart.hpp, the same look). In a plugin:
//   const chart = document.createElement('srf-viz-time-chart');
//   parent.append(chart);                               // in a parent that is a flex column or row it takes the room that is left
//   toolbar.append(chart.controls);                     // 10, 30, 60 seconds and pause
//   const acceleration = chart.cell({ title: 'acceleration', unit: 'm/s²', lines: [{ name: 'x' }, { name: 'y' }, { name: 'z' }] });  // no color: the colors of the axes
//   acceleration.push(message.header.stamp, [x, y, z]); // the time of the message (s). NaN for a line without a value
//   chart.notice('why there is nothing'); chart.clear();   // in the middle ('' = nothing), another App was chosen
// Nothing is drawn while it is not seen. The mouse or ← → read the values at a point, also while it is paused.
import { createElement, elementDefine, eventKeydown, eventPointerleave, eventPointermove, innerHtml, innerText, onConnectedAfter, onConnectedBody, query, replaceChildren, resizeObserver, setInterval, subscribeSwcAppMessageBehaviorConnectedDone } from '@dooboostore/simple-web-component';
import { type CellOptions, TimeChartModel } from '../models/TimeChartModel.ts';
import { LANG_CHANGED } from '../VizAppBody.ts';
import { say, t, tr, type Said } from '../utils/i18n.ts';

const SPANS = [10, 30, 60];  // s
const PERIOD = 50;  // ms (20 pictures a second: with 30 s across, 1 or 2 pixels at a time)
const LEFT = 52, RIGHT = 14;

export interface TimeChart extends HTMLElement {
  readonly controls: HTMLElement;
  cell(options: CellOptions & { title?: Said; unit?: string }): { push(stamp: number, values: readonly number[]): void };
  clear(): void;
  notice(text: Said): void;
}

export default (w: Window) => {
  const tagName = 'srf-viz-time-chart';
  if (w.customElements.get(tagName)) return tagName;

  const make = <K extends keyof HTMLElementTagNameMap>(tag: K, className: string, ...children: (Node | string)[]) => {
    const node = createElement<HTMLElementTagNameMap[K]>(w, tag, { property: { className } });
    node.append(...children);
    return node;
  };
  const seconds = () => w.performance.now() / 1000;

  @elementDefine(tagName, { window: w })
  class TimeChartImpl extends w.HTMLElement implements TimeChart {
    private model = new TimeChartModel();
    private cells: { node: HTMLElement; canvas: HTMLCanvasElement; values: HTMLElement[] }[] = [];
    private cursor: number | null = null;  // 0 … 1
    private dirty = true;
    private said: Said = '';
    private spans = SPANS.map((span) => createElement<HTMLButtonElement>(w, 'button', { innerHtml: String(t('srf-viz.time_chart.s_3', span)), property: { type: 'button', onclick: () => { this.model.span = span; this.press(); } } }));
    private pause = createElement<HTMLButtonElement>(w, 'button', { property: { type: 'button', onclick: () => { this.model.pause(!this.model.frozen, seconds()); this.press(); } } });
    readonly controls = make('div', 'tc-controls', ...this.spans, this.pause);
    @query('.tc-foot') private foot!: HTMLElement | null;
    @query('.tc-notice') private noticeBox!: HTMLElement | null;
    @query('.here') private here!: HTMLElement | null;

    @onConnectedBody
    render() {
      return `
        <style>
          srf-viz-time-chart { position:relative; flex:1; min-width:0; min-height:0; display:flex; flex-direction:column; background:#0b0f15; outline:none; overflow:auto; scrollbar-width:thin; scrollbar-color:#3a4556 transparent; }
          srf-viz-time-chart:focus-visible { box-shadow:inset 0 0 0 1px #2f8a59; }
          .tc-cells, .tc-marks { display:contents; }
          .tc-cell { flex:1; min-height:80px; display:flex; flex-direction:column; }
          .tc-cell[hidden] { display:none; }
          .tc-head { flex:none; height:22px; display:flex; align-items:center; gap:10px; padding:0 14px 0 10px; font-size:12px; color:#8e9bb0; white-space:nowrap; overflow:hidden; }
          .tc-head .title { color:#cdd6e4; font-weight:600; margin-right:-2px; }
          .tc-head .unit { flex:1; }
          .tc-line { display:inline-flex; align-items:center; gap:5px; }
          .tc-line i { width:12px; height:2px; }
          .tc-line b { color:#cdd6e4; font-weight:600; min-width:42px; text-align:right; font-variant-numeric:tabular-nums; }
          .tc-plot { flex:1; min-height:0; position:relative; cursor:crosshair; touch-action:pan-y; }
          .tc-plot canvas { position:absolute; inset:0; width:100%; height:100%; }
          .tc-foot { flex:none; height:20px; position:relative; font-size:12px; color:#8e9bb0; font-variant-numeric:tabular-nums; }
          .tc-foot .mark { position:absolute; top:1px; transform:translateX(-50%); white-space:nowrap; background:#0b0f15; padding:0 3px; }
          .tc-foot .mark.end { transform:translateX(-100%); }
          .tc-foot .mark.here { color:#cdd6e4; }
          .tc-notice { position:absolute; left:50%; top:50%; transform:translate(-50%,-50%); max-width:80%; padding:10px 14px; background:rgba(18,24,33,.92); color:#a9b5c7; font-size:13px; text-align:center; pointer-events:none; }
          .tc-notice:empty { display:none; }
          .tc-controls { display:inline-flex; gap:4px; }
          .tc-controls button { padding:2px 8px; font-size:12px; }
          .tc-controls button[aria-pressed="true"] { background:#173d2a; border-color:#2f8a59; color:#eafff3; }
        </style>
        <div class="tc-cells"></div>
        <div class="tc-foot"><div class="tc-marks"></div><div class="mark here" hidden></div></div>
        <div class="tc-notice"></div>
      `;
    }

    @onConnectedAfter
    onReady() {
      this.tabIndex = 0;
      this.showCells();
      this.showNotice();
      this.press();
    }

    @subscribeSwcAppMessageBehaviorConnectedDone(LANG_CHANGED)
    onLang() {
      this.setAttribute('aria-label', tr('srf-viz.time_chart.chart_over_time_read_the'));
      this.pause.title = tr('srf-viz.time_chart.holds_the_chart_still_values');
      this.dirty = true;
    }

    cell(options: Parameters<TimeChart['cell']>[0]) {
      const index = this.model.addCell(options), canvas = make('canvas', '');
      const values = options.lines.map(() => make('b', '', '-'));
      const lines = this.model.cells[index].lines.map(({ name, color }, i) => {
        const key = make('i', '');
        key.style.background = color;
        return make('span', 'tc-line', key, say(make('span', ''), name), values[i]);
      });
      const node = make('div', 'tc-cell', make('div', 'tc-head', say(make('span', 'title'), options.title ?? ''), make('span', 'unit', options.unit ?? ''), ...lines), make('div', 'tc-plot', canvas));
      this.cells.push({ node, canvas, values });
      this.showCells();
      return { push: (stamp: number, list: readonly number[]) => this.model.push(index, stamp, list, seconds()) };
    }

    clear() {
      this.model.clear();
      this.press();
    }

    notice(text: Said) {
      this.said = text;
      if (this.noticeBox) this.showNotice();
    }

    @onConnectedAfter
    private showNotice() { say(this.noticeBox!, this.said); }

    @replaceChildren('.tc-cells')
    private showCells() { return this.cells.map(({ node }) => node); }

    private press() {
      const { span, frozen } = this.model;
      this.spans.forEach((button, i) => button.setAttribute('aria-pressed', String(SPANS[i] === span)));
      this.pause.setAttribute('aria-pressed', String(!!frozen));
      say(this.pause, frozen ? t('srf-viz.time_chart.resume') : t('srf-viz.common.pause'));
      this.showMarks();
      this.dirty = true;
    }

    @innerHtml('.tc-marks')
    private showMarks() {
      const { span, frozen } = this.model;
      return [0, 1, 2, 3, 4].map((part) => {
        const at = -span * (5 - part) / 5;
        return `<div class="mark" style="left:calc(${LEFT}px + (100% - ${LEFT + RIGHT}px) * ${part / 5})">${t('srf-viz.time_chart.s_3', at)}</div>`;
      }).join('') + `<div class="mark end" style="left:100%">${frozen ? t('srf-viz.time_chart.paused') : t('srf-viz.time_chart.now')}</div>`;
    }

    private point(x: number | null) {
      this.cursor = x === null || x < 0 || x > 1 ? null : x;
      this.dirty = true;
    }

    @eventPointermove
    onMove(event: PointerEvent) {
      const box = this.foot!.getBoundingClientRect();
      this.point((event.clientX - box.left - LEFT) / Math.max(1, box.width - LEFT - RIGHT));
    }

    @eventPointerleave
    onLeave() { this.point(null); }

    @eventKeydown
    onKey(event: KeyboardEvent) {
      const step = event.key === 'ArrowLeft' ? -1 : event.key === 'ArrowRight' ? 1 : 0;
      if (!step) return;
      event.preventDefault();
      this.point(Math.max(0, Math.min(1, (this.cursor ?? 1) + step * 0.005)));
    }

    @resizeObserver
    onResize() { this.dirty = true; }

    @setInterval(PERIOD)
    onTime() {
      if ((this.model.frozen && !this.dirty) || this.offsetParent === null || !this.cells.length) return;
      w.requestAnimationFrame(() => { this.dirty = false; if (this.foot) this.draw(); });
    }

    private draw() {
      const { cursor, model } = this, here = this.here!;
      const width = this.foot!.clientWidth, ratio = w.devicePixelRatio || 1;
      const plot = Math.max(1, width - LEFT - RIGHT);
      model.view(Math.round(plot), cursor, seconds()).forEach((view, index) => {
        const { node, canvas, values } = this.cells[index], cell = model.cells[index];
        if (node.hidden === view.shown) node.hidden = !view.shown;
        if (!view.shown) return;
        view.values.forEach((value, i) => {
          const text = Number.isFinite(value) ? value.toFixed(cell.digits) : '-';
          if (values[i].textContent !== text) values[i].textContent = text;
        });
        const height = canvas.clientHeight;
        const across = Math.round(width * ratio), down = Math.round(height * ratio);
        if (canvas.width !== across || canvas.height !== down) { canvas.width = across; canvas.height = down; }
        const context = canvas.getContext('2d')!;
        context.setTransform(ratio, 0, 0, ratio, 0, 0);
        context.clearRect(0, 0, width, height);
        const top = 2, bottom = height - 7;
        const y = (value: number) => bottom - (value - view.low) / (view.high - view.low) * (bottom - top);
        const line = (x0: number, y0: number, x1: number, y1: number) => { context.beginPath(); context.moveTo(x0, y0); context.lineTo(x1, y1); context.stroke(); };
        context.font = '12px system-ui, sans-serif';
        context.textAlign = 'right';
        context.textBaseline = 'middle';
        context.lineWidth = 1;
        context.strokeStyle = '#1c2532';
        context.fillStyle = '#8e9bb0';
        const every = Math.ceil(14 / ((bottom - top) / (view.ticks.length - 1)));  // in a low cell the numbers must not touch
        for (const [i, tick] of view.ticks.entries()) {
          const at = Math.round(y(tick)) + 0.5;
          line(LEFT, at, LEFT + plot, at);
          if (i % every === 0) context.fillText(tick.toFixed(view.tickDigits), LEFT - 6, Math.max(6, at));
        }
        for (let part = 0; part <= 5; ++part) { const at = Math.round(LEFT + plot * part / 5) + 0.5; line(at, top, at, bottom); }
        context.lineWidth = 1.5;
        context.lineJoin = context.lineCap = 'round';
        for (const stroke of view.strokes) {
          context.strokeStyle = context.fillStyle = cell.lines[stroke.line].color;
          context.beginPath();
          if (stroke.points.length === 1) {
            context.arc(LEFT + stroke.points[0].x * plot, y(stroke.points[0].y), 1.5, 0, 7);
            context.fill();
            continue;
          }
          for (const point of stroke.points) context.lineTo(LEFT + point.x * plot, y(point.y));
          context.stroke();
        }
        if (cursor !== null) {
          context.lineWidth = 1;
          context.strokeStyle = '#667286';
          const at = Math.round(LEFT + cursor * plot) + 0.5;
          line(at, top, at, bottom);
        }
      });
      here.hidden = cursor === null;
      if (cursor === null) return;
      here.textContent = `-${tr('srf-viz.time_chart.s_3', ((1 - cursor) * model.span).toFixed(1))}`;
      here.style.left = `${Math.max(LEFT, Math.min(width - 36, LEFT + cursor * plot))}px`;
    }
  }

  return tagName;
};
