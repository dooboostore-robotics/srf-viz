// <srf-viz-toast>: one short message at the bottom right that goes away by itself
import { elementDefine, onConnectedBody, query, updateClass } from '@dooboostore/simple-web-component';
import { say, type Said } from '../utils/i18n.ts';

export interface Toast extends HTMLElement {
  /** ok: something worked (green), else it did not (red). The next message takes the place of this one */
  show(text: Said, ms: number, ok: boolean): void;
}

export default (w: Window) => {
  const tagName = 'srf-viz-toast';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class ToastImpl extends w.HTMLElement implements Toast {
    private timer = 0;
    @query('.toast') private box!: HTMLElement;

    @onConnectedBody
    render() {
      return '<div class="toast"></div>';
    }

    @updateClass('.toast')
    show(text: Said, ms: number, ok: boolean) {
      w.clearTimeout(this.timer);
      this.timer = w.setTimeout(() => this.hide(), ms);
      say(this.box, text);
      return { ok, show: true };
    }

    @updateClass('.toast')
    private hide() { return { show: false }; }
  }

  return tagName;
};
