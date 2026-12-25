// <srf-view-tabs>: the tabs of the views in the middle, and "+ ▾" to open again what was closed
import { elementDefine } from '@dooboostore/simple-web-component';
import { tr } from '../utils/i18n.ts';
import { el } from '../utils/el.ts';

export interface View { id: string; title: string; closable: boolean; closed: boolean }

/** What the tabs ask of the page (pages/viewer/viewer.js) */
export interface ViewTabsPage {
  activate(id: string): void;
  open(id: string): void;
  close(id: string): void;
}

export interface ViewTabs extends HTMLElement {
  page: ViewTabsPage;
  /** all views, the closed ones too. New ones come last */
  show(views: Iterable<View>, active: string | null): void;
  /** the button of a shown view: plugins get it as view.tab, and their own click listeners run after page.activate */
  tab(id: string): HTMLButtonElement | undefined;
}

export default (w: Window) => {
  const tagName = 'srf-view-tabs';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class ViewTabsImpl extends w.HTMLElement implements ViewTabs {
    page!: ViewTabsPage;
    private views: View[] = [];
    private tabs = new Map<string, HTMLButtonElement>();
    private menu?: HTMLElement;
    private list = el('div', { id: 'view-tab-list' });
    private add = el('button', { id: 'view-add', className: 'view-add', type: 'button', title: tr('Open a view (closed ones, one robot)'), ariaHasPopup: 'menu', onclick: () => (this.menu ? this.closeMenu() : this.openMenu()) }, '+ ▾');

    constructor() {
      super();
      w.document.addEventListener('pointerdown', ({ target }) => { if (target !== this.add && !this.menu?.contains(target as Node)) this.closeMenu(); }, true);
      w.document.addEventListener('keydown', (event) => { if (event.key === 'Escape') this.closeMenu(); }, true);
    }

    show(views: Iterable<View>, active: string | null) {
      if (!this.list.parentNode) this.append(this.list, this.add);
      this.views = [...views];
      for (const [id, tab] of this.tabs) if (!this.views.some((view) => view.id === id)) { tab.remove(); this.tabs.delete(id); }
      for (const view of this.views) {
        if (!this.tabs.has(view.id)) this.tabs.set(view.id, this.newTab(view));
        const tab = this.tabs.get(view.id)!;
        tab.firstChild!.nodeValue = view.title;
        tab.hidden = view.closed;
        tab.classList.toggle('active', view.id === active);
      }
    }

    tab(id: string) { return this.tabs.get(id); }

    private newTab({ id, title, closable }: View) {
      const tab = el('button', { type: 'button', className: 'view-tab', onclick: () => this.page.activate(id) }, title);
      tab.dataset.view = id;
      if (closable) tab.append(el('span', { className: 'view-tab-close', title: tr('Close this view (open it again with + ▾)'), onclick: (event) => { event.stopPropagation(); this.page.close(id); } }, '×'));
      this.list.append(tab);
      return tab;
    }

    private openMenu() {
      const closed = this.views.filter((view) => view.closed).map(({ id, title }) =>
        el('button', { type: 'button', role: 'menuitem', onclick: () => { this.closeMenu(); this.page.open(id); } }, title));
      this.menu = el('div', { className: 'view-add-menu', role: 'menu' }, ...(closed.length ? closed : [el('div', { className: 'muted' }, tr('All views are open'))]));
      const { left, bottom } = this.add.getBoundingClientRect();
      this.menu.style.left = `${Math.max(4, Math.min(left, w.innerWidth - 220))}px`;
      this.menu.style.top = `${bottom + 2}px`;
      w.document.body.append(this.menu);
      this.add.ariaExpanded = 'true';
      closed[0]?.focus();
    }

    private closeMenu() {
      if (!this.menu) return;
      this.menu.remove();
      this.menu = undefined;
      this.add.ariaExpanded = 'false';
    }
  }

  return tagName;
};
