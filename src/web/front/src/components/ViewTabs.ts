// <srf-viz-view-tabs>: the tabs of the views in the middle, and "+ ▾" to open again what was closed
import { Inject } from '@dooboostore/simple-boot';
import { attribute, createElement, elementDefine, eventClickDelegateLight, eventDocument, insertBeforeEnd, onConnectedAfter, onConnectedBefore, onConnectedBody, query, subscribeSwcAppMessageBehaviorConnectedDone } from '@dooboostore/simple-web-component';
import { LANG_CHANGED } from '../VizAppBody.ts';
import type { View } from '../models/View.ts';
import { ViewService } from '../services/ViewService.ts';
import { say, t, tr } from '../utils/i18n.ts';

export default (w: Window) => {
  const tagName = 'srf-viz-view-tabs';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class ViewTabs extends w.HTMLElement {
    private views!: ViewService;
    private menu?: HTMLElement;
    private closeTip = '';
    @query('.view-add') private button!: HTMLElement;
    @query('#view-tab-list') private list!: HTMLElement;

    @onConnectedBefore
    take(@Inject({ symbol: ViewService.SYMBOL }) views: ViewService) {
      this.views = views;
      views.changes.subscribe(() => this.draw());
    }

    @onConnectedBody
    render() {
      return '<div id="view-tab-list"></div><button id="view-add" class="view-add" type="button" aria-haspopup="menu">+ ▾</button>';
    }

    @subscribeSwcAppMessageBehaviorConnectedDone(LANG_CHANGED)
    @attribute('.view-add', 'title', { valueKey: 'add' })
    @attribute((tabs: HTMLElement) => [...tabs.querySelectorAll('.view-tab-close')], 'title', { valueKey: 'close' })
    renderLang() {
      const tips = { add: tr('srf-viz.view_tabs.open_a_view_closed_ones'), close: tr('srf-viz.view_tabs.close_this_view_open_it') };
      this.closeTip = tips.close;
      return tips;
    }

    /** a tab for every view, the closed ones too. New ones come last */
    @onConnectedAfter
    draw() {
      const views = this.views.all(), active = this.views.active();
      for (const tab of [...this.list.children]) if (!views.some((view) => view.tab === tab)) tab.remove();
      for (const view of views) {
        const tab = view.tab ??= this.newTab(view);
        say(tab.firstChild as HTMLElement, view.title);
        tab.hidden = view.closed;
        tab.classList.toggle('active', view === active);
      }
    }

    // onclick and not a delegate: a plugin's own listener on its tab has to run after ours
    @insertBeforeEnd('#view-tab-list')
    private newTab(view: View) {
      const tab = createElement<HTMLButtonElement>(w, 'button', { attrs: { type: 'button', class: 'view-tab', 'data-view': view.id }, property: { onclick: () => view.activate() } });
      tab.append(createElement<HTMLSpanElement>(w, 'span'));
      if (view.closable) tab.append(createElement(w, 'span', { attrs: { class: 'view-tab-close', title: this.closeTip }, property: { textContent: '×', onclick: (event: Event) => { event.stopPropagation(); view.close(); } } }));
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
      const closed = this.views.all().filter((view) => view.closed).map((view) =>
        say(createElement<HTMLButtonElement>(w, 'button', { attrs: { type: 'button', role: 'menuitem' }, property: { onclick: () => { this.closeMenu(); view.open(); } } }), view.title));
      this.menu = createElement(w, 'div', { attrs: { class: 'view-add-menu', role: 'menu' }, innerHtml: closed.length ? '' : `<div class="muted">${t('srf-viz.common.all_views_are_open')}</div>` });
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
