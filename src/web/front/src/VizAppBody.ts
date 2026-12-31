import { Inject } from '@dooboostore/simple-boot';
import { elementDefine, SwcAppMixin, type SwcAppInterface } from '@dooboostore/simple-web-component';
import { AddressRepository } from './repositories/AddressRepository.ts';
import { GatewayRepository } from './repositories/GatewayRepository.ts';
import { AppService } from './services/AppService.ts';
import { CommandService } from './services/CommandService.ts';
import { DrawingService } from './services/DrawingService.ts';
import { EStopService } from './services/EStopService.ts';
import { LanguageService } from './services/LanguageService.ts';
import { NoticeService } from './services/NoticeService.ts';
import { PluginService } from './services/PluginService.ts';
import { TargetService } from './services/TargetService.ts';
import { TopicCatalogService } from './services/TopicCatalogService.ts';
import { TopicService } from './services/TopicService.ts';
import { ViewService } from './services/ViewService.ts';
import type { Lang } from './utils/i18n.ts';

/** published by the app, elements hear it with @subscribeSwcAppMessageBehaviorConnectedDone(LANG_CHANGED) */
export const LANG_CHANGED = 'viz:lang-changed';

export const vizAppBodyTagName = 'swc-app-viz-body';

export interface VizAppBody extends SwcAppInterface {
  changeLang(lang: Lang): void;
  /** every element of the page is there: the page listens, the plugins come, the connection opens. Told again when more elements come, it does nothing */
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
    private notices!: NoticeService;
    private plugins!: PluginService;
    private topics!: TopicCatalogService;
    private views!: ViewService;
    private started = false;

    override onConnected(): void {}
    override onDisconnected(): void {}

    // connect() is done, there is a router: the language once, elements that come later get it too
    override onSwcAppConnected(@Inject({ symbol: AddressRepository.SYMBOL }) address: AddressRepository, @Inject({ symbol: LanguageService.SYMBOL }) languages: LanguageService,
      @Inject({ symbol: GatewayRepository.SYMBOL }) gateway: GatewayRepository, @Inject({ symbol: AppService.SYMBOL }) apps: AppService, @Inject({ symbol: TargetService.SYMBOL }) targets: TargetService, @Inject({ symbol: EStopService.SYMBOL }) stops: EStopService,
      @Inject({ symbol: CommandService.SYMBOL }) commands: CommandService, @Inject({ symbol: NoticeService.SYMBOL }) notices: NoticeService,
      @Inject({ symbol: PluginService.SYMBOL }) plugins: PluginService, @Inject({ symbol: TopicCatalogService.SYMBOL }) topics: TopicCatalogService,
      @Inject({ symbol: ViewService.SYMBOL }) views: ViewService): void {
      this.address = address;
      this.gateway = gateway;
      this.languages = languages;
      this.notices = notices;
      this.plugins = plugins;
      this.topics = topics;
      this.views = views;
      apps.start();
      commands.start();
      targets.start();
      stops.start();
      const chosen = address.values('lang')[0] ?? '';
      this.applyLang(languages.languages().includes(chosen) ? chosen : this.browserLang());
    }

    async start(): Promise<void> {
      const panels = this.querySelector('srf-viz-control-panel');
      if (this.started || !panels) return;  // told also while the texts are still on their way: this body is then the only element
      this.started = true;
      await this.views.start();
      if (this.languages.problem()) this.notices.show(this.languages.problem(), 15000);
      this.plugins.loaded.then(() => this.views.begin());
      const loading = this.plugins.start(panels);
      if (new URLSearchParams(w.location.search).has('debug')) this.showInConsole();
      this.gateway.connect();  // the plugins need not wait for it
      await loading;
      this.topics.watch();
      this.observeMessage(LANG_CHANGED).subscribe(() => this.topics.refresh());  // the gateway answers in the language of the page
    }

    /** ?debug: the state of the page as srfViz in the console, and for the tests */
    private showInConsole() {
      const service = (symbol: symbol) => this.simpleApplication!.sim(symbol);
      Object.assign(w, { srfViz: { apps: service(AppService.SYMBOL), drawing: service(DrawingService.SYMBOL), topics: service(TopicService.SYMBOL), host: this.plugins.page } });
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
