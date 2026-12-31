// <srf-viz-e-stop>: one E-STOP with two buttons: E-STOP (all torque goes) and E-PAUSE (stops, keeps its torque). The buttons are in the window that chooses the apps (utils/viewer.js): one for all robots under the list (all()), one at the end of
// every line (fill()), which also tells the state. The buttons of a line are switches: filled = on. A press always stops, also while it is on; holding one that is on for a second
// resets it. So nobody who presses in a hurry, not knowing that it is on already, gives the arm its torque back.
// The gateway keeps the state (core EStopModel), so every browser, Qt and the terminal say the same. No question before the press, and a press waits behind no other work.
import { Inject } from '@dooboostore/simple-boot';
import { createElement, elementDefine, onConnectedBefore, setInterval } from '@dooboostore/simple-web-component';
import { ServiceService } from '../services/ServiceService.ts';
import { say, t, type Said } from '../utils/i18n.ts';

interface Robot { id: string; label: string; text: string; tooltip: string; press: string; pause_tooltip: string; level: '' | '0' | '1'; on: boolean; alarm: boolean; unknown: boolean; resettable: boolean; reachable: boolean; none: boolean }
interface State { tooltip: string; pause_tooltip: string; robots: Robot[] }
type Kind = 'e_stop' | 'e_pause';
const LEVEL = { e_stop: '0', e_pause: '1' } as const;  // EStop::ReleaseTorque, EStop::HoldTorque of srf-engine
const TOOLTIP = { e_stop: 'tooltip', e_pause: 'pause_tooltip' } as const;

/** What it asks of the page (utils/viewer.js) */
export interface EStopPage {
  toast(text: Said): void;
  /** the state is new: draw the lines again */
  changed(): void;
}
export interface EStop extends HTMLElement {
  page: EStopPage;
  /** the buttons for every connected robot, chosen or not: E-PAUSE, E-STOP */
  all(): HTMLElement[];
  /** the end of the line of the app with this id: its state and its two switches, or a button that says that it has none */
  fill(cell: HTMLElement, id: string): void;
  /** the key r */
  reset(id: string): void;
}

const HOLD_MS = 1000;  // the same in the style sheet
const ICONS = {
  e_pause: '<svg viewBox="0 0 16 16" aria-hidden="true"><rect x="4" y="3" width="3" height="10" rx="1"/><rect x="9" y="3" width="3" height="10" rx="1"/></svg>',
  e_stop: '<svg viewBox="0 0 16 16" aria-hidden="true"><path d="M5.3 1.8h5.4l3.5 3.5v5.4l-3.5 3.5H5.3l-3.5-3.5V5.3z"/></svg>',
};
const NAMES = { e_pause: 'E-PAUSE', e_stop: 'E-STOP' };

export default (w: Window) => {
  const tagName = 'srf-viz-e-stop';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class EStopImpl extends w.HTMLElement implements EStop {
    page: EStopPage = { toast: () => {}, changed: () => {} };
    private stops: State = { tooltip: '', pause_tooltip: '', robots: [] };
    private silent = false;  // the gateway does not answer
    private services!: ServiceService;

    @onConnectedBefore
    take(@Inject({ symbol: ServiceService.SYMBOL }) services: ServiceService) { this.services = services; }

    all() {
      return (['e_pause', 'e_stop'] as const).map((kind) => {
        const all = this.stopButton(kind, t(`srf-viz.${kind}.all`), () => this.press(kind, { all: true }));
        all.classList.add('all');
        all.title = this.stops[TOOLTIP[kind]];
        return all;
      });
    }

    fill(cell: HTMLElement, id: string) {
      const robot = this.find(id), none = robot?.none;
      const shape = JSON.stringify(robot ? [id, robot.level, robot.press, robot.reachable, none] : id);  // no robot: not known yet
      if (cell.dataset.shape !== shape) {  // built only when a button changes: a click must not lose its button (the list is not drawn at all under a finger)
        const focused = cell.contains(w.document.activeElement);
        cell.dataset.shape = shape;
        cell.replaceChildren(...(none ? [this.noButton(t('srf-viz.e_stop.not_here'))] : [createElement(w, 'span', { attrs: { class: 'e-stop-text' } }), this.toggle('e_pause', robot), this.toggle('e_stop', robot)]));
        cell.title = '';
        if (focused) cell.closest<HTMLElement>('[tabindex]')?.focus();  // the button under the keyboard is gone: stay in the line
      }
      if (none) return;
      const text = cell.querySelector('.e-stop-text') as HTMLElement;
      text.className = `e-stop-text${!robot?.level ? '' : robot.level === LEVEL.e_pause ? ' e_pause' : ' e_stop'}`;
      if (this.silent) say(text, t('srf-viz.e_stop.unknown'));
      else if (!robot) say(text, t('srf-viz.e_stop.not_yet'));
      else say(text, t((tr) => [...(robot.alarm || robot.unknown ? [robot.text] : []), ...(robot.level ? [tr('srf-viz.e_stop.hold_to_reset')] : [])].join(' · ')));
      text.title = text.textContent ?? '';
    }

    reset(id: string) {
      const robot = this.find(id);
      if (robot?.resettable) this.askReset(robot);
    }

    private find(id: string) { return this.stops.robots.find((one) => one.id && one.id === id); }

    @setInterval(500)
    refresh() {
      this.call('e_stop/state').then((state) => this.show(state), () => {
        this.silent = true;
        this.page.changed();
      });
    }

    private press(kind: Kind, whom: { id: string } | { all: true }) { this.ask('e_stop/press', { ...whom, level: LEVEL[kind] }, (why) => kind === 'e_stop' ? t('srf-viz.e_stop.not_sent', why) : t('srf-viz.e_pause.not_sent', why)); }

    private call(method: string, params: object = {}) { return this.services.call<State>(method, params, { timeoutMs: 2000, app: '' }); }

    // The gateway answers at once. If it does not, the press did not go out: say so and what is left to do
    private ask(method: string, params: object, failed: (why: string) => Said) {
      this.call(method, params).then((state) => this.show(state), (error: Error) => this.page.toast(failed(error.message)));
    }

    // press: the one this person saw. The robot refuses when somebody pressed again
    private askReset({ id, press }: Robot) { this.ask('e_stop/reset', { id, press }, (why) => why); }

    private stopButton(kind: Kind, text: Said, onclick: (event: MouseEvent) => void) {
      const button = createElement<HTMLButtonElement>(w, 'button', { attrs: { type: 'button', class: `stop-toggle ${kind}` }, property: { onclick, innerHTML: ICONS[kind] } });
      button.append(say(createElement(w, 'span'), text));
      return button;
    }

    private toggle(kind: Kind, robot?: Robot) {
      if (!robot?.reachable) {
        const none = this.stopButton(kind, NAMES[kind], () => {});
        none.disabled = true;
        return say(none, robot?.text ?? t('srf-viz.e_stop.not_yet'), 'title');
      }
      let hold = 0, held = false;
      // detail 0: a key or click(), nobody holds it. The click at the end of a hold is not a press
      const button = this.stopButton(kind, NAMES[kind], (event) => { if (!(held && event.detail > 0)) this.press(kind, { id: robot.id }); });
      const on = robot.level === LEVEL[kind];
      button.setAttribute('aria-pressed', String(on));
      button.title = robot[TOOLTIP[kind]];
      if (!on) return button;
      say(button, t((tr) => [tr('srf-viz.e_stop.hold_to_reset'), ...(kind === 'e_stop' ? [tr('srf-viz.e_stop.torque_comes_back')] : []), tr('srf-viz.e_stop.takes_commands_again')].join('. ')), 'title');
      const end = () => { w.clearTimeout(hold); button.classList.remove('held'); };
      button.addEventListener('pointerdown', (event) => {
        held = false;
        if (event.button !== 0) return;
        button.classList.add('held');
        hold = w.setTimeout(() => { held = true; end(); this.askReset(robot); }, HOLD_MS);
      });
      for (const name of ['pointerup', 'pointerleave', 'pointercancel']) button.addEventListener(name, end);
      button.addEventListener('contextmenu', (event) => event.preventDefault());  // a long touch
      return button;
    }

    private noButton(text: Said) {
      return say(createElement<HTMLButtonElement>(w, 'button', { attrs: { type: 'button', class: 'e-stop-none' }, property: { disabled: true } }), text);
    }

    private show(state: State) {
      this.silent = false;
      this.stops = state;
      this.page.changed();
    }
  }

  return tagName;
};
