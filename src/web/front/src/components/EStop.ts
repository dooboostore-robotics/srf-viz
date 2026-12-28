// <srf-e-stop>: the E-STOP. The buttons are in the window that chooses the apps (utils/viewer.js): one for all robots under the list (all()), one at the end of
// every line (fill()), which also tells the state and has the reset.
// The gateway keeps the state (core EStopModel), so every browser, Qt and the terminal say the same. No question before the press, and a press waits behind no other work.
import { createElement, elementDefine, setInterval } from '@dooboostore/simple-web-component';
import { rpc } from '../utils/gateway.ts';
import { say, t, type Said } from '../utils/i18n.ts';

interface Robot { id: string; label: string; text: string; tooltip: string; press: string; on: boolean; alarm: boolean; unknown: boolean; resettable: boolean; reachable: boolean; none: boolean }
interface State { tooltip: string; robots: Robot[] }

/** What it asks of the page (utils/viewer.js) */
export interface EStopPage {
  toast(text: Said): void;
  /** the state is new: draw the lines again */
  changed(): void;
}
export interface EStop extends HTMLElement {
  page: EStopPage;
  /** the button that stops every connected robot, chosen or not */
  all(): HTMLElement;
  /** the end of the line of the app with this id: its state, reset and E-STOP, or a button that says that it has none */
  fill(cell: HTMLElement, id: string): void;
}

export default (w: Window) => {
  const tagName = 'srf-e-stop';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class EStopImpl extends w.HTMLElement implements EStop {
    page: EStopPage = { toast: () => {}, changed: () => {} };
    private robots: Robot[] = [];
    private tooltip = '';
    private silent = false;  // the gateway does not answer

    all() {
      const all = this.button('e-stop-press e-stop-all', t('srf-viz.e_stop.all'), () => this.press({ all: true }));
      all.title = this.tooltip;
      return all;
    }

    fill(cell: HTMLElement, id: string) {
      const robot = this.robots.find((one) => one.id && one.id === id);
      const shape = JSON.stringify(robot ? [id, robot.resettable, robot.press, robot.reachable, robot.none] : id);  // no robot: not known yet
      if (cell.dataset.shape !== shape) {  // built only when a button comes or goes: a click must not lose its button
        const focused = cell.contains(w.document.activeElement);
        cell.dataset.shape = shape;
        // E-STOP is always there and always in the same place, so the second click of a double click does not land on the reset
        cell.replaceChildren(...(robot?.none ? [this.noButton()] : [
          createElement(w, 'span', { attrs: { class: 'e-stop-text' } }),
          ...(robot?.resettable ? [this.resetButton(robot)] : []),
          robot?.reachable ? this.button('e-stop-press', 'E-STOP', () => this.press({ id })) : this.noButton('E-STOP', robot?.text ?? t('srf-viz.e_stop.not_yet')),
        ]));
        cell.title = '';
        if (focused) cell.closest<HTMLElement>('[tabindex]')?.focus();  // the button under the keyboard is gone: stay in the line
      }
      if (robot?.none) return;
      cell.title = robot?.tooltip ?? '';
      const text = cell.querySelector('.e-stop-text') as HTMLElement;
      if (this.silent) say(text, t('srf-viz.e_stop.unknown'));
      else say(text, !robot ? t('srf-viz.e_stop.not_yet') : robot.alarm || robot.unknown ? robot.text : '');
      text.title = text.textContent ?? '';
    }

    @setInterval(500)
    refresh() {
      rpc('e_stop/state', {}, 2000).then((state: State) => this.show(state), () => {
        this.silent = true;
        this.page.changed();
      });
    }

    private press(whom: { id: string } | { all: true }) { this.ask('e_stop/press', whom, (why) => t('srf-viz.e_stop.not_sent', why)); }

    // The gateway answers at once. If it does not, the press did not go out: say so and what is left to do
    private ask(method: string, params: object, failed: (why: string) => Said) {
      rpc(method, params, 2000).then((state: State) => this.show(state), (error: Error) => this.page.toast(failed(error.message)));
    }

    private button(name: string, text: Said, onclick: () => void) {
      return say(createElement<HTMLButtonElement>(w, 'button', { attrs: { type: 'button', class: name }, property: { onclick } }), text);
    }

    // not there, or (E-STOP) there but out of reach
    private noButton(text: Said = t('srf-viz.e_stop.not_here'), why = text) {
      const none = this.button('e-stop-none', text, () => {});
      none.disabled = true;
      return say(none, why, 'title');
    }

    // press: the one this person saw. The robot refuses when somebody pressed again
    private resetButton({ id, press }: Robot) {
      const reset = this.button('e-stop-reset', t('srf-viz.e_stop.reset'), () => this.ask('e_stop/reset', { id, press }, (why) => why));
      return say(reset, t('srf-viz.e_stop.takes_commands_again'), 'title');
    }

    private show(state: State) {
      this.silent = false;
      this.robots = state.robots;
      this.tooltip = state.tooltip;
      this.page.changed();
    }
  }

  return tagName;
};
