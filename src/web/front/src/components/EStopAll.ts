// <srf-viz-e-stop-all>: E-PAUSE and E-STOP for every connected robot, chosen or not
import { Inject } from '@dooboostore/simple-boot';
import { elementDefine, onConnectedBefore, onConnectedBody, onDisconnected } from '@dooboostore/simple-web-component';
import { EStopService } from '../services/EStopService.ts';
import { t } from '../utils/i18n.ts';
import { StopButton } from './StopButton.ts';

export interface EStopAll extends HTMLElement {
  /** the same as a click on the button */
  press(kind: EStopService.Kind): void;
}

export default (w: Window) => {
  const tagName = 'srf-viz-e-stop-all';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class EStopAllImpl extends w.HTMLElement implements EStopAll {
    private stops!: EStopService;
    private buttons: StopButton[] = [];

    @onConnectedBefore
    take(@Inject({ symbol: EStopService.SYMBOL }) stops: EStopService) { this.stops = stops; }

    @onConnectedBody
    render() {
      this.buttons = (['e_pause', 'e_stop'] as const).map((kind) => {
        const button = new StopButton(kind, t(`srf-viz.${kind}.all`), { press: () => this.press(kind) });
        button.element.classList.add('all');
        button.element.title = this.stops.tooltip(kind);
        return button;
      });
      return this.buttons.map(({ element }) => element);
    }

    @onDisconnected
    leave() { for (const button of this.buttons) button.breakOff(); }

    press(kind: EStopService.Kind) { this.stops.press(kind, { all: true }); }
  }

  return tagName;
};
