import { elementDefine, SwcAppMixin, type SwcAppInterface } from '@dooboostore/simple-web-component';
import { LANG_CHANGED, type Lang, persistLang, resolveInitialLang } from './utils/lang.ts';
import { urlState } from './utils/url_state.ts';

export const vizAppBodyTagName = 'swc-app-viz-body';

export interface VizAppBody extends SwcAppInterface { changeLang(lang: Lang): void }

export const defineVizAppBody = async (w: Window) => {
  const existing = w.customElements.get(vizAppBodyTagName);
  if (existing) return existing;

  @elementDefine(vizAppBodyTagName, { window: w, extends: 'body' })
  class VizAppBodyImpl extends SwcAppMixin(w.HTMLBodyElement) implements VizAppBody {
    override onConnected(): void {}
    override onDisconnected(): void {}

    // connect() is done, there is a router: what the address says, then the language once, elements that come later get it too
    override onSwcAppConnected(): void {
      urlState.connect(this.router!);
      this.applyLang(resolveInitialLang(w));
    }

    changeLang(lang: Lang): void {
      persistLang(w, lang);
      this.applyLang(lang);
      // Plugins of other repositories and viewer.js write their texts once, with tr(): open the page again for them
      w.location.reload();
    }

    /** the pairs t(en, ko) follow the two variables (GlobalStyle), what CSS cannot switch follows the message */
    private applyLang(lang: Lang): void {
      this.dataset.lang = w.document.documentElement.lang = lang;
      this.style.setProperty('--show-en', lang === 'en' ? 'block' : 'none');
      this.style.setProperty('--show-ko', lang === 'ko' ? 'block' : 'none');
      this.publishMessage({ type: LANG_CHANGED, data: lang });
    }
  }

  return w.customElements.whenDefined(vizAppBodyTagName);
};

export default defineVizAppBody;
