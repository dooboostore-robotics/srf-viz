// <srf-display-list>: a box for every display (the grid, what plugins draw): shown or not, the color it is drawn in, its name
import { elementDefine, eventChangeDelegateLight } from '@dooboostore/simple-web-component';
import { el } from '../utils/el.ts';

export interface Display { key: string; label: string; /** a CSS background */ color?: string }

/** What the list asks of the page (pages/viewer/viewer.js) */
export interface DisplayListPage { set(key: string, on: boolean): void }

export interface DisplayList extends HTMLElement {
  page: DisplayListPage;
  add(display: Display, on: boolean): void;
  /** switched somewhere else, like a button above the map. A key that is not listed is fine */
  mark(key: string, on: boolean): void;
}

export default (w: Window) => {
  const tagName = 'srf-display-list';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class DisplayListImpl extends w.HTMLElement implements DisplayList {
    page!: DisplayListPage;
    private boxes = new Map<string, HTMLInputElement>();

    add({ key, label, color }: Display, on: boolean) {
      const box = el('input', { type: 'checkbox', checked: on }), swatch = el('span', { className: 'swatch' });
      box.dataset.key = key;
      if (color) swatch.style.background = color;
      this.boxes.set(key, box);
      this.append(el('label', {}, box, swatch, label));
    }

    mark(key: string, on: boolean) {
      const box = this.boxes.get(key);
      if (box) box.checked = on;
    }

    @eventChangeDelegateLight('input')
    onSwitch(event: Event) {
      const box = event.target as HTMLInputElement;
      this.page.set(box.dataset.key!, box.checked);
    }
  }

  return tagName;
};
