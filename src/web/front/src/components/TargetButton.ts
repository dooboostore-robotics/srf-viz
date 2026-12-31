// <srf-viz-target-button>: "Targets ★ robot1 +1 ▾" in the header, opens and closes the menu that chooses them
import { Inject } from '@dooboostore/simple-boot';
import { attribute, createElement, elementDefine, eventClickDelegateLight, eventDocument, onConnectedAfter, onConnectedBefore, onConnectedBody, query, subscribeSwcAppMessageBehaviorConnectedDone } from '@dooboostore/simple-web-component';
import { LANG_CHANGED } from '../VizAppBody.ts';
import { AppService } from '../services/AppService.ts';
import { TargetService } from '../services/TargetService.ts';
import { t, tr } from '../utils/i18n.ts';

export default (w: Window) => {
  const tagName = 'srf-viz-target-button';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class TargetButton extends w.HTMLElement {
    private apps!: AppService;
    private targets!: TargetService;
    private menu?: HTMLElement;
    @query('#target-button') private button!: HTMLElement;
    @query('#target-text') private text!: HTMLElement;

    @onConnectedBefore
    take(@Inject({ symbol: AppService.SYMBOL }) apps: AppService, @Inject({ symbol: TargetService.SYMBOL }) targets: TargetService) {
      this.apps = apps;
      this.targets = targets;
    }

    // there without any App too: its menu adds the first one
    @onConnectedBody
    render() {
      return `<button id="target-button" type="button" aria-haspopup="listbox" aria-expanded="false">${t('srf-viz.common.targets')} <span id="target-text" class="target-text"></span> ▾</button>`;
    }

    @subscribeSwcAppMessageBehaviorConnectedDone(LANG_CHANGED)
    @attribute('#target-button', 'title')
    renderLang() { return tr('srf-viz.app_header.targets_robots_that_receive_the'); }

    @onConnectedAfter
    start() {
      this.targets.changes.subscribe(() => this.show());
      this.apps.added.subscribe(() => this.show());
      this.apps.replaced.subscribe(() => this.show());
      this.apps.cleared.subscribe(() => this.show());
      this.show();
    }

    private show() { this.text.textContent = this.apps.size() ? this.targets.text() : ''; }

    @eventClickDelegateLight('#target-button')
    onClick() {
      if (this.menu) this.close();
      else this.open();
    }

    @eventDocument('pointerdown', { capture: true })
    onOutside({ target }: Event) { if (!this.menu?.contains(target as Node) && !this.button.contains(target as Node)) this.close(); }

    /** also when the focus is not in the menu */
    @eventDocument('keydown', { capture: true })
    onKey(event: KeyboardEvent) {
      if (!this.menu || event.key !== 'Escape') return;
      event.stopPropagation();
      this.close();
      this.button.focus();
    }

    private open() {
      const { right, bottom } = this.button.getBoundingClientRect();
      this.menu = createElement<HTMLElement>(w, 'srf-viz-target-menu', { attrs: { class: 'target-menu', role: 'listbox', 'aria-multiselectable': 'true', tabindex: '-1' } });
      this.menu.style.right = `${Math.max(4, w.innerWidth - right)}px`;
      this.menu.style.top = `${bottom + 4}px`;
      w.document.body.append(this.menu);
      this.button.ariaExpanded = 'true';
    }

    private close() {
      if (!this.menu) return;
      this.menu.remove();
      this.menu = undefined;
      this.button.ariaExpanded = 'false';
    }
  }

  return tagName;
};
