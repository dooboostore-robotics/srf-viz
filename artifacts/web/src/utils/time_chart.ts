// 시간 축 하나를 같이 쓰는 선 그래프의 계산 (화면: components/TimeChart.ts). include/srf_viz/core/time_chart.hpp 와 같은 규칙 (Qt 는 그것을 그린다): 한쪽을 고치면
// 다른 쪽도 고친다.
// 칸: { title, unit, lines: [{ name, color }], gap = 0.5 (s: 이보다 떨어진 값은 잇지 않는다), minRange = 1 (세로 폭의 최소), floor (아래 끝을 고정),
//   wrap (한 바퀴: 각도 360), digits = 2, optional (값이 한 번도 안 온 칸은 자리를 차지하지 않는다) }
import type { Said } from './i18n.ts';

const KEEP = 60, STALE = 3;  // s

// 세 축은 어디서나 같은 색: x 빨강 · y 초록 · z 파랑 (ROS). 초록을 밝게 해서 적록 색각에도 갈린다
export const AXIS_COLORS = ['#ff5c5c', '#8be8b4', '#4d94ff'];
export interface Line { name: Said; /** 없으면 차례대로 축의 색 */ color?: string }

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

interface CellRules { lines: Required<Line>[]; gap: number; minRange: number; digits: number; wrap: number; optional: boolean; floor?: number }
export type CellOptions = Partial<Omit<CellRules, 'lines'>> & { lines: Line[] };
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
    this.cells.push({ gap: 0.5, minRange: 1, digits: 2, wrap: 0, optional: false, ...cell, lines: cell.lines.map((line, i) => ({ color: AXIS_COLORS[i] ?? '#cdd6e4', ...line })) });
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
