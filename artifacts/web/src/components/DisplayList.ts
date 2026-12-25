// <srf-display-list>: a box for every display (the grid, what plugins draw): shown or not, the color it is drawn in, its name
import { createElement, elementDefine, eventChangeDelegateLight, insertBeforeEnd, onConnectedAfter, onConnectedBody, replaceChildren } from '@dooboostore/simple-web-component';
import { say, type Said } from '../utils/i18n.ts';

export interface Display { key: string; label: Said; /** a CSS background */ color?: string }

/** What the list asks of the page (utils/viewer.js) */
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
    private lines = new Map<string, { line: HTMLElement; box: HTMLInputElement }>();

    @onConnectedBody
    render() {
      return '<div class="displays"></div>';
    }

    /** those that were added before there was a body */
    @onConnectedAfter
    @replaceChildren('.displays')
    fill() { return [...this.lines.values()].map(({ line }) => line); }

    @insertBeforeEnd('.displays')
    add({ key, label, color }: Display, on: boolean) {
      const line = createElement(w, 'label', { innerHtml: '<input type="checkbox"><span class="swatch"></span>' });
      const [box, swatch] = line.children as unknown as [HTMLInputElement, HTMLElement];
      box.checked = on;
      box.dataset.key = key;
      if (color) swatch.style.background = color;
      line.append(say(createElement<HTMLSpanElement>(w, 'span'), label));
      this.lines.set(key, { line, box });
      return line;
    }

    mark(key: string, on: boolean) {
      const line = this.lines.get(key);
      if (line) line.box.checked = on;
    }

    @eventChangeDelegateLight('input')
    onSwitch(event: Event) {
      const box = event.target as HTMLInputElement;
      this.page.set(box.dataset.key!, box.checked);
    }
  }

  return tagName;
};
