// <srf-viz-view-apps>: the box at the bottom left of 2D and 3D when there are several Apps: a line for every target, a column for every kind of display, a tick where it is drawn. The first line is for all of them
import { Inject } from '@dooboostore/simple-boot';
import { elementDefine, eventChangeDelegateLight, onConnectedAfter, onConnectedBefore, setInterval } from '@dooboostore/simple-web-component';
import type { App } from '../models/App.ts';
import { AppService } from '../services/AppService.ts';
import { DisplayService } from '../services/DisplayService.ts';
import { DrawnAppService } from '../services/DrawnAppService.ts';
import { TargetService } from '../services/TargetService.ts';
import { ViewService } from '../services/ViewService.ts';
import { displayColumns, type DisplayColumn } from '../utils/displayColumns.ts';
import { say, t, type Said } from '../utils/i18n.ts';

/** off: switched off in the tool bar, for every App */
interface Column extends DisplayColumn { off: boolean }
interface Line { origin: string; label: string; reference: boolean; live: boolean; drawn: boolean; extra: DrawnAppService.Note | null; shows: boolean[] }

export default (w: Window) => {
  const tagName = 'srf-viz-view-apps';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class ViewApps extends w.HTMLElement {
    private apps!: AppService;
    private displays!: DisplayService;
    private drawn!: DrawnAppService;
    private targets!: TargetService;
    private views!: ViewService;
    private columns: Column[] = [];
    private written = '';

    @onConnectedBefore
    take(@Inject({ symbol: AppService.SYMBOL }) apps: AppService, @Inject({ symbol: DisplayService.SYMBOL }) displays: DisplayService, @Inject({ symbol: DrawnAppService.SYMBOL }) drawn: DrawnAppService,
      @Inject({ symbol: TargetService.SYMBOL }) targets: TargetService, @Inject({ symbol: ViewService.SYMBOL }) views: ViewService) {
      this.apps = apps;
      this.displays = displays;
      this.drawn = drawn;
      this.targets = targets;
      this.views = views;
    }

    @onConnectedAfter
    start() {
      this.views.activated.subscribe(() => this.refresh());
      this.targets.changes.subscribe(() => this.refresh());
      this.targets.references.subscribe(() => this.refresh());
      this.displays.changes.subscribe(() => this.refresh());
      this.apps.redrawn.subscribe(() => this.refresh());
    }

    /** the timer: whether an App is still heard, and the notes of the plugins */
    @setInterval(500)
    refresh() {
      this.hidden = !this.views.active()?.drawsApps || this.apps.size() < 2 || !this.targets.origins().length;
      if (this.hidden) return;
      this.columns = displayColumns(new Set(this.displays.all().map(({ key }) => key))).map((column) => ({ ...column, off: column.keys.every((key) => !this.displays.isOn(key)) }));
      const lines = this.targeted().map((app) => this.lineOf(app)), now = JSON.stringify([this.columns, lines]);
      if (now === this.written) return;
      this.written = now;
      this.write(lines);
    }

    private targeted() { return this.targets.origins().map((origin) => this.apps.get(origin)).filter((app): app is App => !!app).sort((a, b) => a.origin.localeCompare(b.origin)); }

    private lineOf(app: App): Line {
      const { origin, name, settings } = app;
      return {
        origin, label: this.apps.label(origin), reference: origin === this.targets.reference(), live: app.live(), drawn: !this.drawn.hidden().has(name), extra: this.drawn.noteOf?.(origin) ?? null,
        shows: this.columns.map(({ keys, off }) => !off && keys.some((key) => settings[key] !== false)),
      };
    }

    private write(lines: Line[]) {
      const title = w.document.createElement('div'), table = w.document.createElement('table'), head = table.createTHead(), names = head.insertRow(), all = head.insertRow(), body = table.createTBody();
      const th = (row: HTMLTableRowElement, inside: Said | HTMLElement, className = '') => {
        const cell = w.document.createElement('th');
        if (inside instanceof w.HTMLElement) cell.append(inside); else say(cell, inside as Said);
        cell.className = className;
        row.append(cell);
      };
      title.className = 'view-apps-title';
      say(title, t('srf-viz.viewer.apps_what_to_draw_reference'));
      table.className = 'view-app-table';
      for (const text of [t('srf-viz.viewer.all'), t('srf-viz.common.robot'), ...this.columns.map(({ label }) => label)]) th(names, text);
      all.className = 'view-app-all';
      th(all, this.box(lines.every(({ drawn }) => drawn), t('srf-viz.viewer.show_or_hide_all_apps')));
      th(all, t('srf-viz.viewer.all'), 'view-app-all-label');
      this.columns.forEach(({ label }, i) => th(all, this.box(lines.every(({ shows }) => shows[i]), t('srf-viz.viewer.show_or_hide_for_all', label), '', i)));
      for (const line of lines) this.writeLine(body.insertRow(), line);
      this.replaceChildren(title, table);
    }

    private writeLine(row: HTMLTableRowElement, { origin, label, reference, live, drawn, extra, shows }: Line) {
      row.className = `view-app${reference ? ' focus' : ''}`;
      row.insertCell().append(this.box(drawn, t('srf-viz.viewer.show_or_hide_this_robot'), origin));
      const who = row.insertCell(), dot = w.document.createElement('span'), name = w.document.createElement('span');
      who.className = 'view-app-who';
      dot.className = `dot ${live ? 'on' : 'off'}`;
      name.className = 'view-app-name';
      name.textContent = (reference ? '★ ' : '') + label;
      say(name, reference ? t('srf-viz.viewer.reference_follow_info_line_goals') : origin, 'title');
      who.append(dot, name);
      if (extra?.note) {
        const note = w.document.createElement('div');
        note.className = `view-app-note ${extra.tone || ''}`;
        who.append(say(note, extra.note));
      }
      this.columns.forEach(({ label: what, keys, off }, i) => {
        const box = this.box(shows[i], off ? t('srf-viz.viewer.off_in_the_tool_bar', keys.join(', ')) : t((tr) => `${label}: ${tr(what)} (${keys.join(', ')})`), origin, i);
        box.classList.toggle('globally-off', off);
        row.insertCell().append(box);
      });
    }

    /** origin: '' = all the Apps. column: none = whether the App is drawn at all */
    private box(checked: boolean, title: Said, origin = '', column?: number) {
      const box = w.document.createElement('input');
      box.type = 'checkbox';
      box.checked = checked;
      box.dataset.origin = origin;
      if (column !== undefined) box.dataset.column = String(column);
      return say(box, title, 'title');
    }

    @eventChangeDelegateLight('input')
    onChange(event: Event) {
      const { checked, dataset: { origin, column } } = event.target as HTMLInputElement, apps = this.targeted().filter((app) => !origin || app.origin === origin);
      if (column === undefined) {
        const hidden = new Set(origin ? this.drawn.hidden() : []);
        for (const { name } of apps) if (checked) hidden.delete(name); else hidden.add(name);
        this.drawn.hide(hidden);
      } else {
        const { keys, off } = this.columns[Number(column)];
        if (checked && off) for (const key of keys) this.displays.set(key, true);
        for (const app of apps) this.apps.setDisplays(app, keys, checked);
      }
      this.refresh();
    }
  }

  return tagName;
};
