// <srf-diagnostics>: the state of every App, and its items to unfold (plugins/diagnostics collects them)
import { createElement, elementDefine, onConnectedAfter, onConnectedBody, replaceChildren, updateStyle } from '@dooboostore/simple-web-component';
import { inEach, line, tText } from './shared.ts';
import { textIn, type Lang } from '../utils/i18n.ts';

export interface DiagnosticStatus { name: string; level: number; message?: string; hardware_id?: string; values?: { key: string; value: string }[] }
export interface AppDiagnostics {
  /** 'name#id', '' = from this viewer itself */
  origin: string;
  label: string;
  /** the level of the whole App, undefined: nobody says it */
  level?: number;
  /** from diagnostic_aggregator, else collected here */
  aggregated: boolean;
  items: { status: DiagnosticStatus; label: string; depth: number }[];
}

export interface Diagnostics extends HTMLElement { show(apps: AppDiagnostics[]): void }

const LEVELS = ['OK', 'WARN', 'ERROR', 'STALE'];
const nameOf = (level: number) => LEVELS[level] ?? String(level);
const colorOf = (level: number) => (level >= 3 ? 'var(--muted)' : level === 2 ? 'var(--bad)' : level === 1 ? 'var(--warn)' : 'var(--accent)');

export default (w: Window) => {
  const tagName = 'srf-diagnostics';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class DiagnosticsImpl extends w.HTMLElement implements Diagnostics {
    private unfolded = new Set<string>();  // stays so when everything is drawn again
    private apps?: AppDiagnostics[];

    @onConnectedBody
    render() {
      return '<div class="diag-summary"></div><div class="diag-list"></div>';
    }

    show(apps: AppDiagnostics[]) {
      this.apps = apps;
      this.draw();
    }

    /** also when it was shown before there was a body */
    @onConnectedAfter
    @replaceChildren('.diag-summary', { valueKey: 'summary' })
    @updateStyle('.diag-summary', { valueKey: 'style' })
    @replaceChildren('.diag-list', { valueKey: 'lines' })
    draw() {
      const { apps } = this;
      if (!apps) return undefined;
      const nothing = () => tText('srf-viz.diagnostics.no_diagnostics');
      const summary = (lang: Lang) => apps.map(({ label, level, aggregated }) =>
        `${label || textIn(lang, 'srf-viz.diagnostics.overall')}: ${level === undefined ? textIn(lang, 'srf-viz.diagnostics.no_state') : nameOf(level)} (${aggregated ? 'agg' : textIn(lang, 'srf-viz.common.collected_here')})`).join(' · ');
      const worst = Math.max(-1, ...apps.map((app) => app.level ?? -1));
      const lines = apps.flatMap(({ origin, label, items }) => [
        ...(origin ? [line('muted', label)] : []),
        ...items.map((item) => this.item(item, `${origin} ${item.status.name || item.label}`)),
      ]);
      return {
        summary: apps.length ? inEach(summary) : nothing(),
        style: { color: worst < 0 ? 'var(--muted)' : colorOf(worst) },
        lines: lines.length ? lines : [line('muted', ...nothing())],
      };
    }

    private item({ status, label, depth }: AppDiagnostics['items'][number], key: string) {
      const title = createElement(w, 'summary', { attrs: { class: 'name' }, property: { textContent: `${label} [${nameOf(status.level)}]` } });
      title.style.color = colorOf(status.level);
      const details = createElement<HTMLDetailsElement>(w, 'details', { attrs: { class: 'diag' }, property: { open: this.unfolded.has(key), ontoggle: () => { this.unfolded[details.open ? 'add' : 'delete'](key); } } });
      details.append(title,
        line('msg', status.message || '-'),
        ...(status.hardware_id ? [line('kv', `hardware_id: ${status.hardware_id}`)] : []),
        ...(status.values ?? []).map(({ key: name, value }) => line('kv', `${name} = ${value}`)));
      details.style.marginLeft = depth ? '14px' : '0';
      return details;
    }
  }

  return tagName;
};
