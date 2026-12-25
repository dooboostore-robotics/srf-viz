// <srf-view-tabs>: the tabs of the views in the middle, and "+ ▾" to open again what was closed
import { attribute, createElement, elementDefine, eventClickDelegateLight, eventDocument, insertBeforeEnd, onConnectedAfter, onConnectedBody, query, replaceChildren, subscribeSwcAppMessageBehaviorConnectedDone, swcAppMessage, type SwcAppMessage } from '@dooboostore/simple-web-component';
import { LANG_CHANGED, type Lang } from '../VizAppBody.ts';
import { t } from './shared.ts';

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
    private closeTip = '';
    @query('.view-add') private button!: HTMLElement;

    @onConnectedBody
    render() {
      return '<div id="view-tab-list"></div><button id="view-add" class="view-add" type="button" aria-haspopup="menu">+ ▾</button>';
    }

    /** those that were made before there was a body */
    @onConnectedAfter
    @replaceChildren('#view-tab-list')
    fill() { return [...this.tabs.values()]; }

    @subscribeSwcAppMessageBehaviorConnectedDone(LANG_CHANGED)
    @attribute('.view-add', 'title', { valueKey: 'add' })
    @attribute((tabs: HTMLElement) => [...tabs.querySelectorAll('.view-tab-close')], 'title', { valueKey: 'close' })
    renderLang(@swcAppMessage { data }: SwcAppMessage<Lang>) {
      const tips = data === 'ko'
        ? { add: '보기 열기 (닫은 것 · 로봇 하나의 것)', close: '이 보기 닫기 (+ ▾에서 다시 연다)' }
        : { add: 'Open a view (closed ones, one robot)', close: 'Close this view (open it again with + ▾)' };
      this.closeTip = tips.close;
      return tips;
    }

    show(views: Iterable<View>, active: string | null) {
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

    // onclick and not a delegate: a plugin's own listener on its tab has to run after ours
    @insertBeforeEnd('#view-tab-list')
    private newTab({ id, title, closable }: View) {
      const tab = createElement<HTMLButtonElement>(w, 'button', { attrs: { type: 'button', class: 'view-tab', 'data-view': id }, property: { textContent: title, onclick: () => this.page.activate(id) } });
      if (closable) tab.append(createElement(w, 'span', { attrs: { class: 'view-tab-close', title: this.closeTip }, property: { textContent: '×', onclick: (event: Event) => { event.stopPropagation(); this.page.close(id); } } }));
      return tab;
    }

    @eventClickDelegateLight('.view-add')
    onAdd() {
      if (this.menu) this.closeMenu();
      else this.openMenu();
    }

    @eventDocument('pointerdown', { capture: true })
    onOutside({ target }: Event) { if (target !== this.button && !this.menu?.contains(target as Node)) this.closeMenu(); }

    @eventDocument('keydown', { capture: true })
    onKey(event: KeyboardEvent) { if (event.key === 'Escape') this.closeMenu(); }

    private openMenu() {
      const closed = this.views.filter((view) => view.closed).map(({ id, title }) =>
        createElement(w, 'button', { attrs: { type: 'button', role: 'menuitem' }, property: { textContent: title, onclick: () => { this.closeMenu(); this.page.open(id); } } }));
      this.menu = createElement(w, 'div', { attrs: { class: 'view-add-menu', role: 'menu' }, innerHtml: closed.length ? '' : `<div class="muted">${t('All views are open', '모든 보기가 열려 있다')}</div>` });
      this.menu.append(...closed);
      const { left, bottom } = this.button.getBoundingClientRect();
      this.menu.style.left = `${Math.max(4, Math.min(left, w.innerWidth - 220))}px`;
      this.menu.style.top = `${bottom + 2}px`;
      w.document.body.append(this.menu);
      this.button.ariaExpanded = 'true';
      closed[0]?.focus();
    }

    private closeMenu() {
      if (!this.menu) return;
      this.menu.remove();
      this.menu = undefined;
      this.button.ariaExpanded = 'false';
    }
  }

  return tagName;
};
