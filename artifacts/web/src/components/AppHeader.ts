// <srf-app-header>: the line at the top (what we are connected to, targets, language, folding the sides)
import { elementDefine, eventChange, onConnectedBody, subscribeSwcAppMessageBehaviorConnectedDone, swcAppMessage, type SwcAppMessage } from '@dooboostore/simple-web-component';
import type { VizAppBody } from '../VizAppBody.ts';
import { tr } from '../utils/i18n.ts';
import { LANG_CHANGED, LANGS, type Lang } from '../utils/lang.ts';

export default (w: Window) => {
  const tagName = 'srf-app-header';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class AppHeader extends w.HTMLElement {
    @onConnectedBody
    render() {
      return `
        <header>
          <button id="toggle-left" class="pane-toggle" type="button" title="${tr('Fold the left side')}" aria-label="${tr('Fold the left side')}" aria-pressed="true">◧</button>
          <div class="brand">srf <span>web</span></div>
          <div class="status"><span id="ws-dot" class="dot"></span><span id="ws-text">websocket</span></div>
          <div id="robot-status" class="status"><span id="robot-dot" class="dot"></span><span id="robot-text">robot</span></div>
          <div class="spacer"></div>
          <div id="target-picker" class="target-picker" hidden>
            <button id="target-button" type="button" aria-haspopup="listbox" aria-expanded="false" title="${tr('Targets: robots that receive the commands · reference ★: view, goals, initialpose')}">${tr('Targets')} <span id="target-text" class="target-text"></span> ▾</button>
          </div>
          <select id="language" class="language" aria-label="Language">${Object.keys(LANGS).map((code) => `<option value="${code}">${code.toUpperCase()}</option>`).join('')}</select>
          <button id="toggle-right" class="pane-toggle" type="button" title="${tr('Fold the right side')}" aria-label="${tr('Fold the right side')}" aria-pressed="true">◨</button>
        </header>
      `;
    }

    @subscribeSwcAppMessageBehaviorConnectedDone(LANG_CHANGED)
    showLang(@swcAppMessage message: SwcAppMessage<Lang>) {
      const select = this.querySelector<HTMLSelectElement>('#language')!;
      select.value = message.data!;
      select.title = LANGS[message.data!];
    }

    @eventChange('#language')
    onLangChange(event: Event) {
      this.ownerDocument.querySelector<HTMLElement & VizAppBody>('#app')!.changeLang((event.target as HTMLSelectElement).value as Lang);
    }
  }

  return tagName;
};
