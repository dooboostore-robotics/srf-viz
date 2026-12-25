// <srf-app-header>: the line at the top (what we are connected to, targets, language, folding the sides)
import { attribute, elementDefine, eventChange, onConnectedBody, property, subscribeSwcAppMessageBehaviorConnectedDone, swcAppMessage, type SwcAppMessage } from '@dooboostore/simple-web-component';
import type { VizAppBody } from '../VizAppBody.ts';
import { LANG_CHANGED, LANGS, type Lang } from '../utils/lang.ts';
import { t } from './shared.ts';

export default (w: Window) => {
  const tagName = 'srf-app-header';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class AppHeader extends w.HTMLElement {
    @onConnectedBody
    render() {
      return `
        <header>
          <button id="toggle-left" class="pane-toggle" type="button" aria-pressed="true">◧</button>
          <div class="brand">srf <span>web</span></div>
          <div class="status"><span id="ws-dot" class="dot"></span><span id="ws-text">websocket</span></div>
          <div id="robot-status" class="status"><span id="robot-dot" class="dot"></span><span id="robot-text">robot</span></div>
          <div class="spacer"></div>
          <div id="target-picker" class="target-picker" hidden>
            <button id="target-button" type="button" aria-haspopup="listbox" aria-expanded="false">${t('Targets', '대상')} <span id="target-text" class="target-text"></span> ▾</button>
          </div>
          <select id="language" class="language" aria-label="Language">${Object.keys(LANGS).map((code) => `<option value="${code}">${code.toUpperCase()}</option>`).join('')}</select>
          <button id="toggle-right" class="pane-toggle" type="button" aria-pressed="true">◨</button>
        </header>
      `;
    }

    @subscribeSwcAppMessageBehaviorConnectedDone(LANG_CHANGED)
    @attribute('#language', 'title', { valueKey: 'name' })
    @attribute('#toggle-left', 'title', { valueKey: 'left' })
    @attribute('#toggle-left', 'aria-label', { valueKey: 'left' })
    @attribute('#toggle-right', 'title', { valueKey: 'right' })
    @attribute('#toggle-right', 'aria-label', { valueKey: 'right' })
    @attribute('#target-button', 'title', { valueKey: 'targets' })
    renderLang(@swcAppMessage { data: lang = 'en' }: SwcAppMessage<Lang>) {
      const tips = lang === 'ko'
        ? { left: '왼쪽 접기 · 펼치기', right: '오른쪽 접기 · 펼치기', targets: '대상: 명령을 같이 받는 로봇 · 기준 ★: 화면 · 목표 · initialpose' }
        : { left: 'Fold the left side', right: 'Fold the right side', targets: 'Targets: robots that receive the commands · reference ★: view, goals, initialpose' };
      return { name: LANGS[lang], ...tips };
    }

    @subscribeSwcAppMessageBehaviorConnectedDone(LANG_CHANGED)
    @property('#language', 'value')
    selectLang(@swcAppMessage { data }: SwcAppMessage<Lang>) { return data; }

    @eventChange('#language')
    onLangChange(event: Event) {
      this.ownerDocument.querySelector<HTMLElement & VizAppBody>('#app')!.changeLang((event.target as HTMLSelectElement).value as Lang);
    }
  }

  return tagName;
};
