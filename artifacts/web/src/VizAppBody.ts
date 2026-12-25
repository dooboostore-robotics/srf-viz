import { StorageUtils } from '@dooboostore/core-web';
import { elementDefine, SwcAppMixin, type SwcAppInterface } from '@dooboostore/simple-web-component';

/** published by the app, elements hear it with @subscribeSwcAppMessageBehaviorConnectedDone(LANG_CHANGED) */
export const LANG_CHANGED = 'viz:lang-changed';
export const LANGS = { en: 'English', ko: '한국어' };
export type Lang = keyof typeof LANGS;

const LAST_ADDRESS = 'srf.view';
const SECRET = /token|pin$|pass|secret|password/i;

export const vizAppBodyTagName = 'swc-app-viz-body';

export interface VizAppBody extends SwcAppInterface { changeLang(lang: Lang): void }

export const defineVizAppBody = async (w: Window) => {
  const existing = w.customElements.get(vizAppBodyTagName);
  if (existing) return existing;

  @elementDefine(vizAppBodyTagName, { window: w, extends: 'body' })
  class VizAppBodyImpl extends SwcAppMixin(w.HTMLBodyElement) implements VizAppBody {
    override onConnected(): void {}
    override onDisconnected(): void {}

    // connect() is done, there is a router: first the address, then the language once, elements that come later get it too
    override onSwcAppConnected(): void {
      this.openAddress();
      const chosen = this.router!.getSearchParams().get('lang') ?? '';
      this.applyLang(Object.hasOwn(LANGS, chosen) ? chosen as Lang : this.browserLang());
    }

    /** What is chosen in the page is in the query. The bare address opens what this browser showed last. Secrets do not stay in it */
    private openAddress(): void {
      const router = this.router!, secrets = [...router.getSearchParams().keys()].filter((name) => SECRET.test(name));
      if (secrets.length) router.replaceDeleteSearchParam(secrets);
      try {
        const last = router.getSearch() ? '' : StorageUtils.getLocalStorageItem(LAST_ADDRESS, w);
        if (last) router.replace(`${router.getPathName()}?${last}`);
      } catch { /* a browser that keeps nothing: the defaults */ }
      router.observable.subscribe(({ triggerPoint, searchParams }) => {
        if (triggerPoint !== 'end') return;
        const shown = new URLSearchParams(searchParams);
        shown.delete('debug');
        try { StorageUtils.setLocalStorageItem(LAST_ADDRESS, shown.toString(), w); } catch { /* only in the address */ }
      });
    }

    private browserLang(): Lang { return (w.navigator.language ?? '').toLowerCase().startsWith('ko') ? 'ko' : 'en'; }

    changeLang(lang: Lang): void {
      this.router!.replaceUpsertSearchParam({ lang: lang === this.browserLang() ? [] : [lang] });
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
