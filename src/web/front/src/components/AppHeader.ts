// <srf-viz-app-header>: the line at the top: what we are connected to and the language, between them the targets (TargetButton), at both ends folding a side (SideToggle)
import { Inject } from '@dooboostore/simple-boot';
import { attribute, elementDefine, eventChange, onConnectedAfter, onConnectedBefore, onConnectedBody, property, query, subscribeSwcAppMessageBehaviorConnectedDone, swcAppMessage, type SwcAppMessage } from '@dooboostore/simple-web-component';
import { LANG_CHANGED, type VizAppBody } from '../VizAppBody.ts';
import { GatewayRepository } from '../repositories/GatewayRepository.ts';
import { AppService } from '../services/AppService.ts';
import { LanguageService } from '../services/LanguageService.ts';
import { TargetService } from '../services/TargetService.ts';
import { say, t, type Lang } from '../utils/i18n.ts';

export default (w: Window) => {
  const tagName = 'srf-viz-app-header';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class AppHeader extends w.HTMLElement {
    private languages!: LanguageService;
    private gateway!: GatewayRepository;
    private apps!: AppService;
    private targets!: TargetService;
    @query('#ws-dot') private vizDot!: HTMLElement;
    @query('#ws-text') private vizText!: HTMLElement;
    @query('#app-status') private robot!: HTMLElement;
    @query('#app-dot') private robotDot!: HTMLElement;
    @query('#app-text') private robotText!: HTMLElement;

    @onConnectedBefore
    take(@Inject({ symbol: LanguageService.SYMBOL }) languages: LanguageService, @Inject({ symbol: GatewayRepository.SYMBOL }) gateway: GatewayRepository,
      @Inject({ symbol: AppService.SYMBOL }) apps: AppService, @Inject({ symbol: TargetService.SYMBOL }) targets: TargetService) {
      this.languages = languages;
      this.gateway = gateway;
      this.apps = apps;
      this.targets = targets;
    }

    @onConnectedBody
    render() {
      return `
        <header>
          <srf-viz-side-toggle data-side="left"></srf-viz-side-toggle>
          <div class="brand">srf <span>web</span></div>
          <div class="status"><span id="ws-dot" class="dot"></span><span id="ws-text">websocket</span></div>
          <div id="app-status" class="status"><span id="app-dot" class="dot"></span><span id="app-text">${t('srf-viz.common.robot_2')}</span></div>
          <div class="spacer"></div>
          <srf-viz-target-button></srf-viz-target-button>
          <select id="language" class="language" aria-label="Language">${this.languages.languages().map((code) => `<option value="${code}">${code.toUpperCase()}</option>`).join('')}</select>
          <srf-viz-side-toggle data-side="right"></srf-viz-side-toggle>
        </header>
      `;
    }

    @subscribeSwcAppMessageBehaviorConnectedDone(LANG_CHANGED)
    @attribute('#language', 'title')
    renderLang(@swcAppMessage { data: lang = 'en' }: SwcAppMessage<Lang>) { return new Intl.DisplayNames([lang], { type: 'language' }).of(lang) ?? lang; }

    @subscribeSwcAppMessageBehaviorConnectedDone(LANG_CHANGED)
    @property('#language', 'value')
    selectLang(@swcAppMessage { data }: SwcAppMessage<Lang>) { return data; }

    @onConnectedAfter
    start() {
      this.gateway.opened.subscribe(() => this.showViz());
      this.gateway.closed.subscribe(() => this.showViz());
      this.targets.connections.subscribe(() => this.showRobot());
      this.apps.added.subscribe(() => this.showRobot());
      this.apps.cleared.subscribe(() => this.showRobot());
      this.showViz();
      this.showRobot();
    }

    private showViz() {
      const on = this.gateway.isOpen();
      this.vizDot.className = `dot ${on ? 'on' : 'off'}`;
      say(this.vizText, on ? t('srf-viz.viewer.viz_connected') : t('srf-viz.viewer.viz_not_connected'));
    }

    /** once there are Apps, the target menu shows which of them are connected */
    private showRobot() {
      const on = this.targets.isConnected();
      this.robot.hidden = this.apps.size() > 0;
      this.robotDot.className = `dot ${on ? 'on' : 'off'}`;
      say(this.robotText, on ? t('srf-viz.viewer.robot_connected') : t('srf-viz.viewer.robot_not_connected'));
    }

    @eventChange('#language')
    onLangChange(event: Event) {
      this.ownerDocument.querySelector<HTMLElement & VizAppBody>('#app')!.changeLang((event.target as HTMLSelectElement).value);
    }
  }

  return tagName;
};
