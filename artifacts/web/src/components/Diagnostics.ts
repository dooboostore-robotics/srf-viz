// <srf-diagnostics>: the state of every robot, and its items to unfold (plugins/diagnostics collects them)
import { elementDefine, onConnectedAfter, onConnectedBody, replaceChildren, updateStyle } from '@dooboostore/simple-web-component';
import { el } from '../utils/el.ts';
import { tText } from './shared.ts';

export interface DiagnosticStatus { name: string; level: number; message?: string; hardware_id?: string; values?: { key: string; value: string }[] }
export interface RobotDiagnostics {
  /** 'name#id', '' = from this viewer itself */
  origin: string;
  label: string;
  /** the level of the whole robot, undefined: nobody says it */
  level?: number;
  /** from diagnostic_aggregator, else collected here */
  aggregated: boolean;
  items: { status: DiagnosticStatus; label: string; depth: number }[];
}

export interface Diagnostics extends HTMLElement { show(robots: RobotDiagnostics[]): void }

const LEVELS = ['OK', 'WARN', 'ERROR', 'STALE'];
const nameOf = (level: number) => LEVELS[level] ?? String(level);
const colorOf = (level: number) => (level >= 3 ? 'var(--muted)' : level === 2 ? 'var(--bad)' : level === 1 ? 'var(--warn)' : 'var(--accent)');

export default (w: Window) => {
  const tagName = 'srf-diagnostics';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class DiagnosticsImpl extends w.HTMLElement implements Diagnostics {
    private unfolded = new Set<string>();  // stays so when everything is drawn again
    private robots?: RobotDiagnostics[];

    @onConnectedBody
    render() {
      return '<div class="diag-summary"></div><div class="diag-list"></div>';
    }

    show(robots: RobotDiagnostics[]) {
      this.robots = robots;
      this.draw();
    }

    /** also when it was shown before there was a body */
    @onConnectedAfter
    @replaceChildren('.diag-summary', { valueKey: 'summary' })
    @updateStyle('.diag-summary', { valueKey: 'style' })
    @replaceChildren('.diag-list', { valueKey: 'lines' })
    draw() {
      const { robots } = this;
      if (!robots) return undefined;
      const nothing = () => tText('No diagnostics', '진단 없음');
      const summary = (overall: string, unknown: string, here: string) => robots.map(({ label, level, aggregated }) =>
        `${label || overall}: ${level === undefined ? unknown : nameOf(level)} (${aggregated ? 'agg' : here})`).join(' · ');
      const worst = Math.max(-1, ...robots.map((robot) => robot.level ?? -1));
      const lines = robots.flatMap(({ origin, label, items }) => [
        ...(origin ? [el('div', { className: 'muted' }, label)] : []),
        ...items.map((item) => this.item(item, `${origin} ${item.status.name || item.label}`)),
      ]);
      return {
        summary: robots.length ? tText(summary('Overall', 'no state', 'collected here'), summary('전체', '상태 없음', '여기서 모음')) : nothing(),
        style: { color: worst < 0 ? 'var(--muted)' : colorOf(worst) },
        lines: lines.length ? lines : [el('div', { className: 'muted' }, ...nothing())],
      };
    }

    private item({ status, label, depth }: RobotDiagnostics['items'][number], key: string) {
      const title = el('summary', { className: 'name' }, `${label} [${nameOf(status.level)}]`);
      title.style.color = colorOf(status.level);
      const details = el('details', { className: 'diag', open: this.unfolded.has(key), ontoggle: () => { this.unfolded[details.open ? 'add' : 'delete'](key); } },
        title,
        el('div', { className: 'msg' }, status.message || '-'),
        ...(status.hardware_id ? [el('div', { className: 'kv' }, `hardware_id: ${status.hardware_id}`)] : []),
        ...(status.values ?? []).map(({ key: name, value }) => el('div', { className: 'kv' }, `${name} = ${value}`)));
      details.style.marginLeft = depth ? '14px' : '0';
      return details;
    }
  }

  return tagName;
};
