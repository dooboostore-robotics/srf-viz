// <srf-view-tools>: the line under the tabs. A group of buttons for every kind of view ('scene': 2D and 3D), only the one of the shown view is seen.
// Fit and follow are always in the group 'scene', the buttons added here switch a setting on or off
import { attribute, elementDefine, onConnectedAfter, onConnectedBody, subscribeSwcAppMessageBehaviorConnectedDone, swcAppMessage, type SwcAppMessage } from '@dooboostore/simple-web-component';
import { el } from '../utils/el.ts';
import { LANG_CHANGED, type Lang } from '../utils/lang.ts';
import { t } from './shared.ts';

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

    private tools: { name: string; key: string; label: string }[] = [];

    @onConnectedBody
    render() {
      return `
        <div class="view-tool-group" data-group="scene" hidden>
          <button id="fit" class="view-tool" type="button">${t('Fit', '맞춤')}</button>
          <label class="view-tool view-follow"><input id="follow" type="checkbox" checked> ${t('follow (F)', '따라가기 (F)')}</label>
        </div>
      `;
    }

    @subscribeSwcAppMessageBehaviorConnectedDone(LANG_CHANGED)
    @attribute('#fit', 'title', { valueKey: 'fit' })
    @attribute('.view-follow', 'title', { valueKey: 'follow' })
    renderLang(@swcAppMessage { data }: SwcAppMessage<Lang>) {
      return data === 'ko'
        ? { fit: '모두 보이게 맞춘다', follow: '기준 ★ 로봇 따라가기 (F 키, Q/Z: 주행 속도)' }
        : { fit: 'Fit all into the view', follow: 'Follow the reference robot ★ (F key; Q/Z: drive speed)' };
    }

    add(name: string, key: string, label: string) {
      if (this.tools.some((tool) => tool.name === name && tool.key === key)) return;
      this.tools.push({ name, key, label });
      this.fill();
    }

    /** a button for each one that has none yet */
    @onConnectedAfter
    fill() {
      if (!this.groups().length) return;  // no body yet
      for (const { name, key, label } of this.tools) {
        const group = this.groups().find((one) => one.dataset.group === name) ?? el('div', { className: 'view-tool-group', hidden: true });
        if ([...group.children].some((one) => (one as HTMLElement).dataset.setting === key)) continue;
        const button = el('button', { type: 'button', className: 'view-tool', onclick: () => this.page.toggle(key) }, label);
        button.dataset.setting = key;
        group.dataset.group = name;
        group.append(button);
        if (!group.parentNode) this.append(group);
      }
      this.sync();
    }

    show(name: string | null) {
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
