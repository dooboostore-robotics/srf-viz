// <srf-viz-app-header>: the line at the top (what we are connected to, targets, language, folding the sides)
import { Inject } from '@dooboostore/simple-boot';
import { attribute, elementDefine, eventChange, onConnectedBefore, onConnectedBody, property, subscribeSwcAppMessageBehaviorConnectedDone, swcAppMessage, type SwcAppMessage } from '@dooboostore/simple-web-component';
import { LANG_CHANGED, type VizAppBody } from '../VizAppBody.ts';
import { LanguageService } from '../services/LanguageService.ts';
import { t, tr, type Lang } from '../utils/i18n.ts';

export default (w: Window) => {
  const tagName = 'srf-viz-app-header';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class AppHeader extends w.HTMLElement {
    private languages!: LanguageService;

    @onConnectedBefore
    take(@Inject({ symbol: LanguageService.SYMBOL }) languages: LanguageService) { this.languages = languages; }

    @onConnectedBody
    render() {
      return `
        <header>
          <button id="toggle-left" class="pane-toggle" type="button" aria-pressed="true">◧</button>
          <div class="brand">srf <span>web</span></div>
          <div class="status"><span id="ws-dot" class="dot"></span><span id="ws-text">websocket</span></div>
          <div id="app-status" class="status"><span id="app-dot" class="dot"></span><span id="app-text">${t('srf-viz.common.robot_2')}</span></div>
          <div class="spacer"></div>
          <srf-viz-e-stop id="e-stop"></srf-viz-e-stop>
          <div id="target-picker" class="target-picker" hidden>
            <button id="target-button" type="button" aria-haspopup="listbox" aria-expanded="false">${t('srf-viz.common.targets')} <span id="target-text" class="target-text"></span> ▾</button>
          </div>
          <select id="language" class="language" aria-label="Language">${this.languages.languages().map((code) => `<option value="${code}">${code.toUpperCase()}</option>`).join('')}</select>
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
      return {
        name: new Intl.DisplayNames([lang], { type: 'language' }).of(lang) ?? lang,
        left: tr('srf-viz.app_header.fold_the_left_side'), right: tr('srf-viz.app_header.fold_the_right_side'), targets: tr('srf-viz.app_header.targets_robots_that_receive_the'),
      };
    }

    @subscribeSwcAppMessageBehaviorConnectedDone(LANG_CHANGED)
    @property('#language', 'value')
    selectLang(@swcAppMessage { data }: SwcAppMessage<Lang>) { return data; }

    @eventChange('#language')
    onLangChange(event: Event) {
      this.ownerDocument.querySelector<HTMLElement & VizAppBody>('#app')!.changeLang((event.target as HTMLSelectElement).value);
    }
  }

  return tagName;
};
