import { StorageUtils } from '@dooboostore/core-web';
import { Inject } from '@dooboostore/simple-boot';
import { elementDefine, SwcAppMixin, type SwcAppInterface } from '@dooboostore/simple-web-component';
import { LanguageService } from './services/LanguageService.ts';
import type { Lang } from './utils/i18n.ts';

/** published by the app, elements hear it with @subscribeSwcAppMessageBehaviorConnectedDone(LANG_CHANGED) */
export const LANG_CHANGED = 'viz:lang-changed';

const LAST_ADDRESS = 'srf.view';
const SECRET = /token|pin$|pass|secret|password/i;

export const vizAppBodyTagName = 'swc-app-viz-body';

export interface VizAppBody extends SwcAppInterface { changeLang(lang: Lang): void }

export const defineVizAppBody = async (w: Window) => {
  const existing = w.customElements.get(vizAppBodyTagName);
  if (existing) return existing;

  @elementDefine(vizAppBodyTagName, { window: w, extends: 'body' })
  class VizAppBodyImpl extends SwcAppMixin(w.HTMLBodyElement) implements VizAppBody {
    private languages!: LanguageService;

    override onConnected(): void {}
    override onDisconnected(): void {}

    // connect() is done, there is a router: first the address, then the language once, elements that come later get it too
    override onSwcAppConnected(@Inject({ symbol: LanguageService.SYMBOL }) languages: LanguageService): void {
      this.languages = languages;
      this.openAddress();
      const chosen = this.router!.getSearchParams().get('lang') ?? '';
      this.applyLang(languages.languages().includes(chosen) ? chosen : this.browserLang());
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

    private browserLang(): Lang { return this.languages.languages().find((lang) => lang === (w.navigator.language ?? '').split('-')[0].toLowerCase()) ?? 'en'; }

    changeLang(lang: Lang): void {
      this.router!.replaceUpsertSearchParam({ lang: lang === this.browserLang() ? [] : [lang] });
      this.applyLang(lang);
    }

    /** the texts of t(key) follow the variables (globalStyle), titles and options are written again, the rest follows the message (a plugin: host.app.observeMessage) */
    private applyLang(lang: Lang): void {
      this.languages.choose(lang);
      this.dataset.lang = w.document.documentElement.lang = lang;
      for (const one of this.languages.languages()) this.style.setProperty(`--show-${one}`, one === lang ? 'inline' : 'none');
      this.languages.sayAgain(this);
      this.publishMessage({ type: LANG_CHANGED, data: lang });
    }
  }

  return w.customElements.whenDefined(vizAppBodyTagName);
};

export default defineVizAppBody;
