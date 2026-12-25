// <srf-toast>: one short message at the bottom right that goes away by itself
import { elementDefine, innerText, onConnectedBody, updateClass } from '@dooboostore/simple-web-component';

export interface Toast extends HTMLElement {
  /** ok: something worked (green), else it did not (red). The next message takes the place of this one */
  show(text: string, ms: number, ok: boolean): void;
}

export default (w: Window) => {
  const tagName = 'srf-toast';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class ToastImpl extends w.HTMLElement implements Toast {
    private timer = 0;

    @onConnectedBody
    render() {
      return '<div class="toast"></div>';
    }

    @innerText('.toast', { valueKey: 'text' })
    @updateClass('.toast', { root: 'auto', valueKey: 'classes' })
    show(text: string, ms: number, ok: boolean) {
      w.clearTimeout(this.timer);
      this.timer = w.setTimeout(() => this.hide(), ms);
      return { text, classes: { ok, show: true } };
    }

    @updateClass('.toast')
    private hide() { return { show: false }; }
  }

  return tagName;
};
