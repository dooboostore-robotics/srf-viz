// <srf-viewer-page>: the whole viewer, the only page (the path never changes, what is chosen goes to the query). Left: topics, middle: the views, right: the panels of the plugins
import { Inject } from '@dooboostore/simple-boot';
import { attribute, elementDefine, onConnectedBefore, onConnectedBody, subscribeSwcAppMessageBehaviorConnectedDone } from '@dooboostore/simple-web-component';
import { LanguageService } from '../services/LanguageService.ts';
import { globalStyle } from '../styles/GlobalStyle.ts';
import { LANG_CHANGED } from '../VizAppBody.ts';
import { t, tr } from '../utils/i18n.ts';

const viewerPageFactory = (w: Window) => {
  const tagName = 'srf-viewer-page';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class ViewerPage extends w.HTMLElement {
    private languages!: LanguageService;

    @onConnectedBefore
    take(@Inject({ symbol: LanguageService.SYMBOL }) languages: LanguageService) { this.languages = languages; }

    @onConnectedBody
    render() {
      return `
        <style>${globalStyle(this.languages.languages())}</style>
        <srf-app-header></srf-app-header>
        <main>
          <div id="left-resizer" class="resizer" role="separator"></div>
          <div id="right-resizer" class="resizer" role="separator"></div>
          <aside id="left">
            <section class="panel" hidden>
              <h2>${t('srf-viz.common.app_topics')}</h2>
              <div id="app-panels"></div>
            </section>
            <section id="topics-section" class="panel grow">
              <h2>${t('srf-viz.common.topics')}</h2>
              <srf-topic-list id="topics"></srf-topic-list>
            </section>
          </aside>
          <section id="stage">
            <div id="view-panel">
              <srf-view-tabs id="view-tabs"></srf-view-tabs>
              <srf-view-tools id="view-tools"></srf-view-tools>
              <div id="view-body">
                <div id="view-apps" hidden></div>
                <div id="view-map" hidden></div>
                <div id="view-panels"></div>
                <button id="mesh-note" type="button" hidden></button>
              </div>
            </div>
            <div id="offline-overlay" class="offline-overlay" hidden>
              <div class="offline-card">
                <strong>${t('srf-viz.common.robot_not_connected')}</strong>
                <div>${t('srf-viz.common.the_last_data_was_cleared')}</div>
              </div>
            </div>
            <div id="hint">${t('srf-viz.common.drag_pan_wheel_zoom_click')}</div>
          </section>
          <aside id="right">
            <div id="control-panel">
              <div id="control-panel-tabs"></div>
              <div id="control-panel-panels"></div>
            </div>
          </aside>
        </main>
        <srf-toast id="toast"></srf-toast>
        <srf-topic-window id="topic-window" class="modal" hidden></srf-topic-window>
      `;
    }

    @subscribeSwcAppMessageBehaviorConnectedDone(LANG_CHANGED)
    @attribute('#left-resizer', 'aria-label', { valueKey: 'left' })
    @attribute('#right-resizer', 'aria-label', { valueKey: 'right' })
    renderLang() {
      return { left: tr('srf-viz.index.width_of_the_left_side'), right: tr('srf-viz.index.width_of_the_right_side') };
    }
  }

  return tagName;
};

export const pageFactories = [viewerPageFactory];
