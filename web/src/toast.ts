// <srf-toast>: one short message at the bottom right that goes away by itself
import { elementDefine } from '@dooboostore/simple-web-component';

export interface Toast extends HTMLElement {
  /** ok: something worked (green), else it did not (red). The next message takes the place of this one */
  show(text: string, ms: number, ok: boolean): void;
}

export default (w: Window & typeof globalThis) => {
  const tagName = 'srf-toast';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class ToastImpl extends w.HTMLElement implements Toast {
    private timer = 0;

    show(text: string, ms: number, ok: boolean) {
      this.textContent = text;
      this.classList.toggle('ok', ok);
      this.classList.add('show');
      w.clearTimeout(this.timer);
      this.timer = w.setTimeout(() => this.classList.remove('show'), ms);
    }
  }

  return tagName;
};
