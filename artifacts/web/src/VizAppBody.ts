import { elementDefine, SwcAppMixin, type SwcAppInterface } from '@dooboostore/simple-web-component';
import { language } from './utils/i18n.ts';
import { LANG_CHANGED, type Lang, persistLang } from './utils/lang.ts';

export const vizAppBodyTagName = 'swc-app-viz-body';

export interface VizAppBody extends SwcAppInterface { changeLang(lang: Lang): void }

export const defineVizAppBody = async (w: Window) => {
  const existing = w.customElements.get(vizAppBodyTagName);
  if (existing) return existing;

  @elementDefine(vizAppBodyTagName, { window: w, extends: 'body' })
  class VizAppBodyImpl extends SwcAppMixin(w.HTMLBodyElement) implements VizAppBody {
    override onConnected(): void {}
    override onDisconnected(): void {}

    // connect() is done: tell the language once, elements that come later get it too
    override onSwcAppConnected(): void {
      w.document.documentElement.lang = language;
      this.publishMessage({ type: LANG_CHANGED, data: language });
    }

    // Opens the page again in the other language: plugins of other repositories write their texts once
    changeLang(lang: Lang): void {
      persistLang(w, lang);
      w.location.reload();
    }
  }

  return w.customElements.whenDefined(vizAppBodyTagName);
};

export default defineVizAppBody;
