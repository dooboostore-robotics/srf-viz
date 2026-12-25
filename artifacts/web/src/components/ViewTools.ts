// <srf-view-tools>: the line under the tabs. A group of buttons for every kind of view ('scene': 2D and 3D), only the one of the shown view is seen.
// index.html puts Fit and follow into the group 'scene'; the buttons added here switch a setting on or off
import { elementDefine } from '@dooboostore/simple-web-component';
import { el } from '../utils/el.ts';

/** What the line asks of the page (pages/viewer/viewer.js) */
export interface ViewToolsPage { isOn(key: string): boolean; toggle(key: string): void }

export interface ViewTools extends HTMLElement {
  page: ViewToolsPage;
  /** a button for a setting. The same one again changes nothing */
  add(group: string, key: string, label: string): void;
  /** null, or a group without buttons: no line at all */
  show(group: string | null): void;
  /** settings changed somewhere else */
  sync(): void;
}

export default (w: Window) => {
  const tagName = 'srf-view-tools';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class ViewToolsImpl extends w.HTMLElement implements ViewTools {
    page!: ViewToolsPage;

    add(name: string, key: string, label: string) {
      const group = this.groups().find((one) => one.dataset.group === name) ?? el('div', { className: 'view-tool-group', hidden: true });
      if ([...group.children].some((one) => (one as HTMLElement).dataset.setting === key)) return;
      const button = el('button', { type: 'button', className: 'view-tool', onclick: () => this.page.toggle(key) }, label);
      button.dataset.setting = key;
      group.dataset.group = name;
      group.append(button);
      if (!group.parentNode) this.append(group);
      this.sync();
    }

    show(name: string | null) {
      for (const group of this.groups()) group.hidden = group.dataset.group !== name || !group.childElementCount;
      this.classList.toggle('has-tools', this.groups().some((group) => !group.hidden));
    }

    sync() {
      for (const button of this.querySelectorAll<HTMLElement>('[data-setting]')) button.classList.toggle('active', this.page.isOn(button.dataset.setting!));
    }

    private groups() { return [...this.children] as HTMLElement[]; }
  }

  return tagName;
};
