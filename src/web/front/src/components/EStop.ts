// <srf-viz-e-stop data-app="id of the App">: the end of a line in the target menu: the state of this one App and its two switches, E-PAUSE (stops, keeps its torque) and E-STOP (all torque goes).
// Filled = on. A press always stops, also while it is on; holding one that is on for a second resets it. So nobody who presses in a hurry, not knowing that it is on already, gives the arm its torque back.
import { Inject } from '@dooboostore/simple-boot';
import { createElement, elementDefine, eventClick, eventKeydown, onConnectedAfter, onConnectedBefore, onDisconnected } from '@dooboostore/simple-web-component';
import { EStopService } from '../services/EStopService.ts';
import { say, t } from '../utils/i18n.ts';
import { StopButton } from './StopButton.ts';

export interface EStop extends HTMLElement {
  /** the state is new */
  refresh(): void;
  /** the keys e and p: the same as a click on the switch */
  press(kind: EStopService.Kind): void;
  /** the key r */
  reset(): void;
}

const NAMES = { e_pause: 'E-PAUSE', e_stop: 'E-STOP' };

export default (w: Window) => {
  const tagName = 'srf-viz-e-stop';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class EStopImpl extends w.HTMLElement implements EStop {
    private stops?: EStopService;
    private shape = '';
    private buttons: StopButton[] = [];

    @onConnectedBefore
    take(@Inject({ symbol: EStopService.SYMBOL }) stops: EStopService) { this.stops = stops; }

    @onConnectedAfter
    refresh() {
      if (!this.stops) return;  // comes again when it is connected
      const id = this.dataset.app!, robot = this.stops.robot(id), none = robot?.none;
      const shape = JSON.stringify(robot ? [id, robot.level, robot.press, robot.reachable, none] : id);  // no robot: not known yet
      if (this.shape !== shape) {  // built only when a button changes: a click must not lose its button (TargetMenu draws nothing at all under a finger)
        const focused = this.contains(w.document.activeElement);
        this.shape = shape;
        this.leave();
        this.buttons = none ? [] : [this.toggle('e_pause', robot), this.toggle('e_stop', robot)];
        this.replaceChildren(...(none ? [this.noButton()] : [createElement(w, 'span', { attrs: { class: 'e-stop-text' } }), ...this.buttons.map(({ element }) => element)]));
        if (focused) this.closest<HTMLElement>('[tabindex]')?.focus();  // the button under the keyboard is gone: stay in the line
      }
      if (!none) this.tell(this.querySelector<HTMLElement>('.e-stop-text')!, this.stops.silent(), robot);
    }

    press(kind: EStopService.Kind) {
      const button = this.querySelector<HTMLButtonElement>(`.stop-toggle.${kind}`), robot = this.stops?.robot(this.dataset.app!);
      if (button && !button.disabled) button.click();
      else this.stops?.notSent(kind, robot?.none ? t('srf-viz.e_stop.not_here') : robot?.text ?? t('srf-viz.e_stop.not_yet'));
    }

    reset() {
      const robot = this.stops?.robot(this.dataset.app!);
      if (robot?.resettable) this.stops!.reset(robot);
    }

    @onDisconnected
    leave() { for (const button of this.buttons) button.breakOff(); }

    /** this cell does not choose its line, also when a finger misses the button */
    @eventClick
    onClick(event: Event) { event.stopPropagation(); }

    /** they are the keys of the button here, not of the line */
    @eventKeydown
    onKey(event: KeyboardEvent) { if (event.key === ' ' || event.key === 'Enter') event.stopPropagation(); }

    private tell(text: HTMLElement, silent: boolean, robot?: EStopService.Robot) {
      text.className = `e-stop-text${!robot?.level ? '' : robot.level === EStopService.LEVEL.e_pause ? ' e_pause' : ' e_stop'}`;
      if (silent) say(text, t('srf-viz.e_stop.unknown'));
      else if (!robot) say(text, t('srf-viz.e_stop.not_yet'));
      else say(text, t((tr) => [...(robot.alarm || robot.unknown ? [robot.text] : []), ...(robot.level ? [tr('srf-viz.e_stop.hold_to_reset')] : [])].join(' · ')));
      text.title = text.textContent ?? '';
    }

    private toggle(kind: EStopService.Kind, robot?: EStopService.Robot) {
      if (!robot?.reachable) {
        const none = new StopButton(kind, NAMES[kind]);
        say(none.element, robot?.text ?? t('srf-viz.e_stop.not_yet'), 'title');
        return none;
      }
      const on = robot.level === EStopService.LEVEL[kind], stops = this.stops!;
      const button = new StopButton(kind, NAMES[kind], { press: () => stops.press(kind, { id: robot.id }), ...(on && { reset: () => stops.reset(robot) }) });
      button.element.ariaPressed = String(on);
      button.element.title = kind === 'e_stop' ? robot.tooltip : robot.pause_tooltip;
      if (on) say(button.element, t((tr) => [tr('srf-viz.e_stop.hold_to_reset'), ...(kind === 'e_stop' ? [tr('srf-viz.e_stop.torque_comes_back')] : []), tr('srf-viz.e_stop.takes_commands_again')].join('. ')), 'title');
      return button;
    }

    private noButton() {
      return say(createElement<HTMLButtonElement>(w, 'button', { attrs: { type: 'button', class: 'e-stop-none' }, property: { disabled: true } }), t('srf-viz.e_stop.not_here'));
    }
  }

  return tagName;
};
