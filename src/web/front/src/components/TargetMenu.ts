// <srf-viz-target-menu>: what the target button opens: a line for every App (TargetRow), the E-STOP for all of them, the servers this viewer connects to. The button opens and closes it
import { Inject } from '@dooboostore/simple-boot';
import { createElement, elementDefine, eventBlurWindow, eventClickDelegateLight, eventDocument, eventFocusin, eventKeydown, eventPointercancelDocument, eventPointerdown, eventPointerupDocument, eventVisibilitychangeDocument, onConnectedAfter, onConnectedBefore, onConnectedBody, onDisconnected, query, setInterval } from '@dooboostore/simple-web-component';
import { AppService } from '../services/AppService.ts';
import { EStopService } from '../services/EStopService.ts';
import { TargetService } from '../services/TargetService.ts';
import { say, t } from '../utils/i18n.ts';
import { isTyping } from '../utils/shortcut.ts';
import type { EStopAll } from './EStopAll.ts';
import type { TargetRow } from './TargetRow.ts';

const STOP_KEYS = ['e', 'p', '!', 'P'];
const CLICK_MS = 100;  // the click comes after the finger is gone

export default (w: Window) => {
  const tagName = 'srf-viz-target-menu';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class TargetMenu extends w.HTMLElement {
    private apps!: AppService;
    private targets!: TargetService;
    private stops!: EStopService;
    private active = '';  // the App of the line the arrow keys are on
    private heard: { unsubscribe(): void }[] = [];
    private readonly fingers = new Set<number>();  // on the menu now: the browser does not call a button under a finger :active
    @query('.target-menu-list') private list!: HTMLElement;
    @query('.target-menu-none') private none!: HTMLElement;
    @query('srf-viz-e-stop-all') private all!: EStopAll;

    @onConnectedBefore
    take(@Inject({ symbol: AppService.SYMBOL }) apps: AppService, @Inject({ symbol: TargetService.SYMBOL }) targets: TargetService, @Inject({ symbol: EStopService.SYMBOL }) stops: EStopService) {
      this.apps = apps;
      this.targets = targets;
      this.stops = stops;
    }

    @onConnectedBody
    render() {
      return `
        <div class="target-menu-head">${t('srf-viz.viewer.target_receives_the_commands_reference')}</div>
        <div class="target-menu-list"></div>
        <div class="target-menu-foot">
          <button type="button" class="target-menu-all">${t('srf-viz.common.select_all')}</button>
          <button type="button" class="target-menu-none">${t('srf-viz.common.select_none')}</button>
          <srf-viz-e-stop-all></srf-viz-e-stop-all>
          <span class="muted">${t('srf-viz.common.space_target_enter_reference_esc')}</span>
        </div>
        <srf-viz-app-servers></srf-viz-app-servers>
      `;
    }

    @onConnectedAfter
    start() {
      say(this, t('srf-viz.viewer.target_robots'), 'ariaLabel');
      say(this.none, t('srf-viz.viewer.keeps_only_the_reference'), 'title');
      this.heard = [this.targets.changes.subscribe(() => this.refresh()), this.stops.changes.subscribe(() => this.refresh())];
      this.refresh();
      this.focusRow(Math.max(0, this.rows().findIndex(({ dataset }) => dataset.origin === this.targets.reference())));
    }

    @onDisconnected
    stop() { for (const one of this.heard.splice(0)) one.unsubscribe(); }

    /** also by itself: how long ago something came */
    @setInterval(500)
    refresh() {
      if (this.fingers.size || this.querySelector('button:active')) return;  // nothing moves while a button is pressed: the press (E-STOP) would be lost or go to another App
      const apps = this.apps.all();
      for (const row of this.rows()) {
        if (apps.some(({ origin }) => origin === row.dataset.origin)) continue;
        if (row.contains(w.document.activeElement)) this.focus();  // the keys go on
        row.remove();
      }
      apps.forEach(({ origin }, i) => {  // both in the same order: a line that stays is not moved, it keeps the focus
        if ((this.list.children[i] as HTMLElement | undefined)?.dataset.origin === origin) return;
        this.list.insertBefore(createElement(w, 'srf-viz-target-row', { attrs: { class: 'target-row', 'data-origin': origin, tabindex: '0', role: 'option' } }), this.list.children[i] ?? null);
      });
      for (const row of this.rows()) row.refresh();
    }

    @eventPointerdown
    onFinger({ pointerId, pointerType }: PointerEvent) { if (pointerType !== 'mouse') this.fingers.add(pointerId); }

    @eventPointerupDocument
    @eventPointercancelDocument
    onLift({ pointerId }: PointerEvent) {
      if (this.fingers.has(pointerId)) w.setTimeout(() => { this.fingers.delete(pointerId); this.refresh(); }, CLICK_MS);
    }

    /** its lift may never be told */
    @eventBlurWindow
    @eventVisibilitychangeDocument
    onAway() { this.fingers.clear(); }

    @eventClickDelegateLight('.target-menu-all')
    onAll() { this.targets.all(); }

    @eventClickDelegateLight('.target-menu-none')
    onNone() { this.targets.none(); }

    @eventFocusin
    onFocus({ target }: Event) { this.active = (target as HTMLElement).closest<HTMLElement>('.target-row')?.dataset.origin ?? this.active; }

    @eventKeydown
    onKey(event: KeyboardEvent) {
      event.stopPropagation();  // the keys of the map (WASD, F) do nothing while this is open
      if (event.ctrlKey || event.metaKey || event.altKey || (event.repeat && !event.key.startsWith('Arrow'))) return;  // Ctrl+R reloads the page, it does not reset an E-STOP
      const target = event.target as HTMLElement;
      if (target !== this && !this.list.contains(target) && (isTyping(target) || !STOP_KEYS.includes(event.key))) return;  // it is for the form of a server or for a button
      const act = this.actOf(event.key, target.closest<TargetRow>('.target-row'));
      if (!act) return;
      event.preventDefault();
      act();
    }

    /** a stop also when the focus is not in the menu */
    @eventDocument('keydown', { capture: true })
    onKeyElsewhere(event: KeyboardEvent) {
      if (!this.contains(event.target as Node) && STOP_KEYS.includes(event.key)) this.onKey(event);
    }

    /** the same keys as in Qt and in the terminal. A stop is for the line that was chosen last when none has the focus, a reset is not */
    private actOf(key: string, under: TargetRow | null): (() => void) | undefined {
      const rows = this.rows(), row = under ?? rows.find(({ dataset }) => dataset.origin === this.active), index = row ? rows.indexOf(row) : -1, origin = row?.dataset.origin;
      switch (key) {
        case 'ArrowDown': return () => this.focusRow(index + 1);
        case 'ArrowUp': return () => this.focusRow(index - 1);
        case 'e': return () => this.press('e_stop', row);
        case 'p': return () => this.press('e_pause', row);
        case '!': return () => this.all.press('e_stop');
        case 'P': return () => this.all.press('e_pause');
        case 'r': return () => under?.reset();
        case ' ': return origin === undefined ? undefined : () => this.targets.set(origin, !this.targets.origins().includes(origin));
        case '*':
        case 'Enter': return origin === undefined ? undefined : () => this.targets.setReference(origin);
      }
    }

    private press(kind: EStopService.Kind, row?: TargetRow) {
      if (row) row.press(kind);
      else this.stops.notSent(kind, t('srf-viz.e_stop.not_yet'));  // the line it was for is gone
    }

    private rows() { return [...this.list.children] as TargetRow[]; }

    private focusRow(index: number) {
      const rows = this.rows(), row = rows[(index + rows.length) % rows.length];
      if (!row) return;
      this.active = row.dataset.origin!;
      row.focus();
    }
  }

  return tagName;
};
