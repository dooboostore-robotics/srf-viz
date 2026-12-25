import { tr } from '../utils/i18n.ts';
import { button, element } from './util.ts';

// 시간 축 하나를 같이 쓰는 선 그래프 여러 칸. 계산은 include/srf_viz/core/time_chart.hpp 와 같은 규칙 (Qt 는 그것을 그린다): 한쪽을 고치면
// 다른 쪽도 고친다.
//   const chart = timeChart(parent);                    // parent 를 채운다 (부모가 flex 세로면 남는 자리를 다 쓴다)
//   toolbar.append(chart.controls);                     // 10 · 30 · 60 초 · 멈춤
//   const acceleration = chart.cell({ title: '가속도', unit: 'm/s²', lines: axisLines() });
//   acceleration.push(message.header.stamp, [x, y, z]); // stamp = 메시지의 시각 (s). 값이 없는 선은 NaN
//   chart.notice('왜 값이 없는지'); chart.clear();       // 가운데 글 ('' 이면 없앤다) · App 을 바꿨을 때
// 칸: { title, unit, lines: [{ name, color }], gap = 0.5 (s: 이보다 떨어진 값은 잇지 않는다), minRange = 1 (세로 폭의 최소), floor (아래 끝을 고정),
//   wrap (한 바퀴: 각도 360), digits = 2, optional (값이 한 번도 안 온 칸은 자리를 차지하지 않는다) }. 보이지 않는 동안에는 그리지 않는다. 마우스를 대거나 ← → 로 그 자리의 값을 읽는다 (멈춘 뒤에도)

const KEEP = 60, SPANS = [10, 30, 60], STALE = 3;  // s
const PERIOD = 50;  // ms (20 fps: 30 초 폭이면 한 번에 1 ~ 2 화소 흐른다)
const LEFT = 52, RIGHT = 14;

// 세 축은 어디서나 같은 색: x 빨강 · y 초록 · z 파랑 (ROS). 초록을 밝게 해서 적록 색각에도 갈린다
export interface Line { name: string; color: string }
export const axisLines = (x = 'x', y = 'y', z = 'z'): Line[] => [{ name: x, color: '#ff5c5c' }, { name: y, color: '#8be8b4' }, { name: z, color: '#4d94ff' }];

function niceStep(raw: number) {
  const power = 10 ** Math.floor(Math.log10(raw));
  for (const factor of [1, 2, 5]) if (factor * power >= raw * (1 - 1e-9)) return factor * power;
  return 10 * power;
}

function lowerBound(list: readonly number[], value: number) {
  let low = 0, high = list.length;
  while (low < high) {
    const middle = (low + high) >> 1;
    if (list[middle] < value) low = middle + 1; else high = middle;
  }
  return low;
}

interface CellRules { lines: Line[]; gap: number; minRange: number; digits: number; wrap: number; optional: boolean; floor?: number }
export type CellOptions = Partial<CellRules> & { lines: Line[] };
interface Samples { stamps: number[]; values: number[][]; seen: boolean }
export interface CellView {
  shown: boolean;
  strokes: { line: number; points: { x: number; y: number }[] }[];
  low: number;
  high: number;
  ticks: number[];
  tickDigits: number;
  values: number[];
}

export class TimeChartModel {
  cells: CellRules[] = [];
  samples: Samples[] = [];
  span = 30;
  offset: number | null = null;
  pushedAt = 0;
  frozen: { samples: Samples[]; end: number } | null = null;
  addCell(cell: CellOptions): number {
    this.cells.push({ gap: 0.5, minRange: 1, digits: 2, wrap: 0, optional: false, ...cell });
    this.samples.push({ stamps: [], values: cell.lines.map(() => []), seen: false });
    return this.cells.length - 1;
  }
  push(cell: number, stamp: number, values: readonly number[], wall: number) {
    if (!Number.isFinite(stamp)) return;
    const newest = this.samples[cell].stamps.at(-1) ?? -Infinity;
    if (stamp <= newest) {
      if (stamp > newest - 1) return;  // 조금 늦게 온 것
      this.clearSamples();  // 보내는 쪽 시계가 뒤로 갔다 (다시 켬): 새로 시작
    }
    const samples = this.samples[cell];
    samples.stamps.push(stamp);
    samples.values.forEach((line, i) => { line.push(values[i] ?? NaN); samples.seen ||= Number.isFinite(values[i]); });
    // 오른쪽 끝 = wall + offset: 보내는 쪽 시계를 따라가고, 값이 끊겨도 흐른다
    this.offset = this.offset === null ? stamp - wall : Math.max(stamp - wall, this.offset - Math.max(0, wall - this.pushedAt));
    this.pushedAt = wall;
    const old = lowerBound(samples.stamps, stamp - KEEP);
    if (old > 256 && old * 4 > samples.stamps.length) {
      samples.stamps.splice(0, old);
      for (const line of samples.values) line.splice(0, old);
    }
  }
  clearSamples() {
    for (const samples of this.samples) { samples.stamps = []; samples.values = samples.values.map(() => []); samples.seen = false; }
    this.offset = null;
  }
  clear() { this.clearSamples(); this.frozen = null; }
  pause(on: boolean, wall: number) {
    if (!on) this.frozen = null;
    else this.frozen ??= { samples: this.samples.map((s) => ({ stamps: s.stamps.slice(), values: s.values.map((line) => line.slice()), seen: s.seen })), end: wall + (this.offset ?? 0) };
  }
  view(columns: number, cursor: number | null, wall: number): CellView[] {
    const samples = this.frozen ? this.frozen.samples : this.samples;
    const end = this.frozen ? this.frozen.end : wall + (this.offset ?? 0);
    return this.cells.map((cell, i) => this.viewOf(cell, samples[i], end, columns, cursor));
  }
  viewOf(cell: CellRules, { stamps, values: lines, seen }: Samples, end: number, columns: number, cursor: number | null): CellView {
    const { span } = this;
    const begin = end - span, width = span / Math.max(columns, 1);
    const first = lowerBound(stamps, begin);
    let last = lowerBound(stamps, end);
    while (stamps[last] === end) ++last;
    const strokes: CellView['strokes'] = [], shown: number[] = [];
    let low = Infinity, high = -Infinity;
    lines.forEach((values, line) => {
      let points: { x: number; y: number }[] = [], column: number | null = null, least = 0, most = 0, before = -1;
      const finish = () => { if (points.length) strokes.push({ line, points }); points = []; };
      // 가로 화소 하나 (시각으로 자른 칸: 흘러가도 칸이 흔들리지 않는다) 마다 최소 · 최대만, 온 차례대로
      const flush = () => {
        if (column === null) return;
        const a = Math.min(least, most), b = Math.max(least, most);
        points.push({ x: (stamps[a] - begin) / span, y: values[a] });
        if (a !== b) points.push({ x: (stamps[b] - begin) / span, y: values[b] });
        column = null;
      };
      for (let i = first; i < last; ++i) {
        const value = values[i];
        if (!Number.isFinite(value)) { flush(); finish(); before = -1; continue; }
        if (before >= 0 && (stamps[i] - stamps[before] > cell.gap || (cell.wrap > 0 && Math.abs(value - values[before]) > cell.wrap / 2))) { flush(); finish(); }
        before = i;
        low = Math.min(low, value);
        high = Math.max(high, value);
        const here = Math.floor(stamps[i] / width);
        if (column !== null && column !== here) flush();
        if (column === null) { column = here; least = most = i; } else {
          if (value < values[least]) least = i;
          if (value > values[most]) most = i;
        }
      }
      flush();
      finish();
      const at = cursor === null ? end : begin + cursor * span;
      let near = lowerBound(stamps, at);
      if (near > 0 && (near === stamps.length || at - stamps[near - 1] < stamps[near] - at)) --near;
      shown.push(near < stamps.length && Math.abs(stamps[near] - at) <= (cursor === null ? STALE : cell.gap) ? values[near] : NaN);
    });
    const fixed = cell.floor !== undefined;
    if (low > high) low = high = cell.floor ?? 0;
    if (cell.floor !== undefined) low = cell.floor;
    const room = 0.05 * (high - low);  // 선이 위아래 끝에 붙지 않게
    high += room;
    if (!fixed) low -= room;
    const step = niceStep(Math.max(cell.minRange, high - low) / 4);
    if (fixed) {
      high = Math.max(high, low + cell.minRange);
    } else if (high - low < cell.minRange) {  // 가운데를 눈금에 맞춰 위아래로 고르게
      const middle = Math.round((low + high) / 2 / step) * step;
      low = Math.min(low, middle - cell.minRange / 2);
      high = Math.max(high, middle + cell.minRange / 2);
    }
    const bottom = Math.floor(low / step + 1e-9) * step, top = Math.ceil(high / step - 1e-9) * step;
    const ticks = Array.from({ length: Math.round((top - bottom) / step) + 1 }, (_, i) => bottom + i * step);
    return { shown: seen || !cell.optional, strokes, low: bottom, high: top, ticks, tickDigits: Math.max(0, -Math.floor(Math.log10(step) + 1e-9)), values: shown };
  }
}

const STYLE = `
.tc { position:relative; flex:1; min-width:0; min-height:0; display:flex; flex-direction:column; background:#0b0f15; outline:none; overflow:auto; scrollbar-width:thin; scrollbar-color:#3a4556 transparent; }
.tc:focus-visible { box-shadow:inset 0 0 0 1px #2f8a59; }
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
.tc-foot span { position:absolute; top:1px; transform:translateX(-50%); white-space:nowrap; background:#0b0f15; padding:0 3px; }
.tc-foot span.end { transform:translateX(-100%); }
.tc-foot span.here { color:#cdd6e4; }
.tc-notice { position:absolute; left:50%; top:50%; transform:translate(-50%,-50%); max-width:80%; padding:10px 14px; background:rgba(18,24,33,.92); color:#a9b5c7; font-size:13px; text-align:center; pointer-events:none; }
.tc-controls { display:inline-flex; gap:4px; }
.tc-controls button { padding:2px 8px; font-size:12px; }
.tc-controls button[aria-pressed="true"] { background:#173d2a; border-color:#2f8a59; color:#eafff3; }
`;

export function timeChart(parent: ParentNode) {
  if (!document.getElementById('time-chart-style')) {
    const style = element('style', '', STYLE);
    style.id = 'time-chart-style';
    document.head.append(style);
  }
  const model = new TimeChartModel();
  const root = element('div', 'tc');
  root.tabIndex = 0;
  root.setAttribute('aria-label', tr('Chart over time: ← → read the values at a point'));
  const foot = element('div', 'tc-foot');
  const notice = element('div', 'tc-notice');
  notice.hidden = true;
  root.append(foot, notice);
  parent.append(root);
  const cells: { cell: CellRules; node: HTMLElement; canvas: HTMLCanvasElement; values: HTMLElement[] }[] = [];
  let cursor: number | null = null;  // 0 … 1
  let dirty = true;

  const controls = element('div', 'tc-controls');
  const spans = SPANS.map((span) => button(controls, tr('%s s', span), () => { model.span = span; press(); }));
  const pause = button(controls, tr('Pause'), () => { model.pause(!model.frozen, performance.now() / 1000); press(); });
  pause.title = tr('Holds the chart still. Values keep coming in meanwhile');
  const here = element('span', 'here');
  const marks = [0, 1, 2, 3, 4, 5].map((part) => {
    const mark = element('span', part === 5 ? 'end' : '');
    mark.style.left = part === 5 ? '100%' : `calc(${LEFT}px + (100% - ${LEFT + RIGHT}px) * ${part / 5})`;
    foot.append(mark);
    return mark;
  });
  foot.append(here);
  function press() {
    spans.forEach((b, i) => b.setAttribute('aria-pressed', String(SPANS[i] === model.span)));
    pause.setAttribute('aria-pressed', String(!!model.frozen));
    pause.textContent = model.frozen ? tr('Resume') : tr('Pause');
    marks.forEach((mark, part) => { mark.textContent = part === 5 ? (model.frozen ? tr('paused') : tr('now')) : tr('%s s', -model.span * (5 - part) / 5); });
    dirty = true;
  }
  press();

  const setCursor = (x: number | null) => { cursor = x === null || x < 0 || x > 1 ? null : x; dirty = true; };
  root.addEventListener('pointermove', (event) => {
    const box = foot.getBoundingClientRect();
    setCursor((event.clientX - box.left - LEFT) / Math.max(1, box.width - LEFT - RIGHT));
  });
  root.addEventListener('pointerleave', () => setCursor(null));
  root.addEventListener('keydown', (event) => {
    const step = event.key === 'ArrowLeft' ? -1 : event.key === 'ArrowRight' ? 1 : 0;
    if (!step) return;
    event.preventDefault();
    setCursor(Math.max(0, Math.min(1, (cursor ?? 1) + step * 0.005)));
  });

  function draw() {
    const width = foot.clientWidth, ratio = window.devicePixelRatio || 1;
    const plot = Math.max(1, width - LEFT - RIGHT);
    const views = model.view(Math.round(plot), cursor, performance.now() / 1000);
    views.forEach((view, index) => {
      const { cell, node, canvas, values } = cells[index];
      if (node.hidden === view.shown) node.hidden = !view.shown;
      if (!view.shown) return;
      view.values.forEach((value, i) => {
        const text = Number.isFinite(value) ? value.toFixed(cell.digits) : '-';
        if (values[i].textContent !== text) values[i].textContent = text;
      });
      const height = canvas.clientHeight;
      const w = Math.round(width * ratio), h = Math.round(height * ratio);
      if (canvas.width !== w || canvas.height !== h) { canvas.width = w; canvas.height = h; }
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
      const every = Math.ceil(14 / ((bottom - top) / (view.ticks.length - 1)));  // 낮은 칸에서 숫자가 겹치지 않게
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
    if (cursor !== null) {
      here.textContent = `-${tr('%s s', ((1 - cursor) * model.span).toFixed(1))}`;
      here.style.left = `${Math.max(LEFT, Math.min(width - 36, LEFT + cursor * plot))}px`;
    }
  }
  setInterval(() => {
    if ((model.frozen && !dirty) || root.offsetParent === null) return;
    requestAnimationFrame(() => { dirty = false; if (cells.length) draw(); });
  }, PERIOD);
  new ResizeObserver(() => { dirty = true; }).observe(root);

  return {
    element: root,
    controls,
    cell(options: CellOptions & { title?: string; unit?: string }) {
      const index = model.addCell(options);
      const node = element('div', 'tc-cell'), head = element('div', 'tc-head'), plot = element('div', 'tc-plot');
      const canvas = element('canvas');
      head.append(element('span', 'title', options.title), element('span', 'unit', options.unit));
      const values = options.lines.map(({ name, color }) => {
        const item = element('span', 'tc-line'), key = element('i'), value = element('b', '', '-');
        key.style.background = color;
        if (name) item.append(key, document.createTextNode(name));
        item.append(value);
        head.append(item);
        return value;
      });
      plot.append(canvas);
      node.append(head, plot);
      foot.before(node);
      cells.push({ cell: model.cells[index], node, canvas, values });
      return { push: (stamp: number, list: readonly number[]) => { model.push(index, stamp, list, performance.now() / 1000); } };
    },
    clear() { model.clear(); press(); },
    notice(text: string) { notice.hidden = !text; if (notice.textContent !== text) notice.textContent = text; },
  };
}
