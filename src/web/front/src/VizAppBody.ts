import { Inject } from '@dooboostore/simple-boot';
import { elementDefine, SwcAppMixin, type SwcAppInterface } from '@dooboostore/simple-web-component';
import { AddressRepository } from './repositories/AddressRepository.ts';
import { GatewayRepository } from './repositories/GatewayRepository.ts';
import { AppService } from './services/AppService.ts';
import { LanguageService } from './services/LanguageService.ts';
import { TargetService } from './services/TargetService.ts';
import type { Lang } from './utils/i18n.ts';

/** published by the app, elements hear it with @subscribeSwcAppMessageBehaviorConnectedDone(LANG_CHANGED) */
export const LANG_CHANGED = 'viz:lang-changed';

export const vizAppBodyTagName = 'swc-app-viz-body';

export interface VizAppBody extends SwcAppInterface {
  changeLang(lang: Lang): void;
  /** every element of the page is there: the page listens, then the connection opens. Told again when more elements come, it does nothing */
  start(): Promise<void>;
}

export const defineVizAppBody = async (w: Window) => {
  const existing = w.customElements.get(vizAppBodyTagName);
  if (existing) return existing;

  @elementDefine(vizAppBodyTagName, { window: w, extends: 'body' })
  class VizAppBodyImpl extends SwcAppMixin(w.HTMLBodyElement) implements VizAppBody {
    private address!: AddressRepository;
    private gateway!: GatewayRepository;
    private languages!: LanguageService;
    private started = false;

    override onConnected(): void {}
    override onDisconnected(): void {}

    // connect() is done, there is a router: first the address, then the language once, elements that come later get it too
    override onSwcAppConnected(@Inject({ symbol: AddressRepository.SYMBOL }) address: AddressRepository, @Inject({ symbol: LanguageService.SYMBOL }) languages: LanguageService,
      @Inject({ symbol: GatewayRepository.SYMBOL }) gateway: GatewayRepository, @Inject({ symbol: AppService.SYMBOL }) apps: AppService, @Inject({ symbol: TargetService.SYMBOL }) targets: TargetService): void {
      this.address = address;
      this.gateway = gateway;
      this.languages = languages;
      address.open();
      apps.start();
      targets.start();
      const chosen = address.values('lang')[0] ?? '';
      this.applyLang(languages.languages().includes(chosen) ? chosen : this.browserLang());
    }

    async start(): Promise<void> {
      if (this.started) return;
      this.started = true;
      await import('./utils/viewer.js');
      this.gateway.connect();
    }

    private browserLang(): Lang { return this.languages.languages().find((lang) => lang === (w.navigator.language ?? '').split('-')[0].toLowerCase()) ?? 'en'; }

    changeLang(lang: Lang): void {
      this.address.keep({ lang: lang === this.browserLang() ? [] : [lang] });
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
