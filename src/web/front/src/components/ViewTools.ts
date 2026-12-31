// <srf-viz-view-tools>: the line under the tabs. A group of buttons for every kind of view ('scene': 2D and 3D), only the one of the shown view is seen.
// Fit and follow are always in the group 'scene', the buttons added here switch a setting on or off
import { Inject } from '@dooboostore/simple-boot';
import { attribute, createElement, elementDefine, onConnectedAfter, onConnectedBefore, onConnectedBody, subscribeSwcAppMessageBehaviorConnectedDone } from '@dooboostore/simple-web-component';
import { LANG_CHANGED } from '../VizAppBody.ts';
import type { View } from '../models/View.ts';
import { ViewService } from '../services/ViewService.ts';
import { say, t, tr, type Said } from '../utils/i18n.ts';

/** What the line asks of the page (utils/viewer.js) */
export interface ViewToolsPage { isOn(key: string): boolean; toggle(key: string): void }

export interface ViewTools extends HTMLElement {
  page: ViewToolsPage;
  /** a button for a setting. group: 'scene' or the id of a view. The same one again changes nothing */
  add(group: string, key: string, label: Said): void;
  /** settings changed somewhere else */
  sync(): void;
}

export default (w: Window) => {
  const tagName = 'srf-viz-view-tools';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class ViewToolsImpl extends w.HTMLElement implements ViewTools {
    page!: ViewToolsPage;

    private tools: { name: string; key: string; label: Said }[] = [];

    @onConnectedBefore
    take(@Inject({ symbol: ViewService.SYMBOL }) views: ViewService) {
      views.changes.subscribe(() => { for (const { id, tools } of views.all()) if (Array.isArray(tools)) for (const { key, label } of tools) this.add(id, key, label); });
      views.activated.subscribe((view) => { this.show(view); this.sync(); });
    }

    @onConnectedBody
    render() {
      return `
        <div class="view-tool-group" data-group="scene" hidden>
          <button id="fit" class="view-tool" type="button">${t('srf-viz.common.fit')}</button>
          <label class="view-tool view-follow"><input id="follow" type="checkbox" checked> ${t('srf-viz.common.follow_f')}</label>
        </div>
      `;
    }

    @subscribeSwcAppMessageBehaviorConnectedDone(LANG_CHANGED)
    @attribute('#fit', 'title', { valueKey: 'fit' })
    @attribute('.view-follow', 'title', { valueKey: 'follow' })
    renderLang() {
      return { fit: tr('srf-viz.view_tools.fit_all_into_the_view'), follow: tr('srf-viz.view_tools.follow_the_reference_robot_f') };
    }

    add(name: string, key: string, label: Said) {
      if (this.tools.some((tool) => tool.name === name && tool.key === key)) return;
      this.tools.push({ name, key, label });
      this.fill();
    }

    /** a button for each one that has none yet */
    @onConnectedAfter
    fill() {
      if (!this.groups().length) return;  // no body yet
      for (const { name, key, label } of this.tools) {
        const group = this.groups().find((one) => one.dataset.group === name) ?? createElement(w, 'div', { attrs: { class: 'view-tool-group', 'data-group': name }, property: { hidden: true } });
        if ([...group.children].some((one) => (one as HTMLElement).dataset.setting === key)) continue;
        group.append(say(createElement<HTMLButtonElement>(w, 'button', { attrs: { type: 'button', class: 'view-tool', 'data-setting': key }, property: { onclick: () => this.page.toggle(key) } }), label));
        if (!group.parentNode) this.append(group);
      }
      this.sync();
    }

    /** no line at all for a view without buttons */
    private show(view: View | null) {
      const name = view?.tools === true ? 'scene' : view?.id;
      for (const group of this.groups()) group.hidden = group.dataset.group !== name;
      this.classList.toggle('has-tools', this.groups().some((group) => !group.hidden));
    }

    sync() {
      for (const button of this.querySelectorAll<HTMLElement>('[data-setting]')) button.classList.toggle('active', this.page.isOn(button.dataset.setting!));
    }

    private groups() { return [...this.children] as HTMLElement[]; }
  }

  return tagName;
};
