// <srf-viz-viewer-page>: the whole viewer, the only page (the path never changes, what is chosen goes to the query). Left: topics, middle: the views, right: the panels of the plugins
import { Inject } from '@dooboostore/simple-boot';
import { attribute, elementDefine, eventContextmenuDocument, eventDocument, onConnectedBefore, onConnectedBody, subscribeSwcAppMessageBehaviorConnectedDone } from '@dooboostore/simple-web-component';
import { LanguageService } from '../services/LanguageService.ts';
import { globalStyle } from '../styles/GlobalStyle.ts';
import { LANG_CHANGED } from '../VizAppBody.ts';
import { t, tr } from '../utils/i18n.ts';

const viewerPageFactory = (w: Window) => {
  const tagName = 'srf-viz-viewer-page';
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
        <srf-viz-app-header></srf-viz-app-header>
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
              <srf-viz-topic-list id="topics"></srf-viz-topic-list>
            </section>
          </aside>
          <section id="stage">
            <div id="view-panel">
              <srf-viz-view-tabs id="view-tabs"></srf-viz-view-tabs>
              <srf-viz-view-tools id="view-tools"></srf-viz-view-tools>
              <div id="view-body">
                <div id="view-over">
                  <div id="view-boxes">
                    <div id="view-apps" hidden></div>
                    <div id="view-map" hidden></div>
                  </div>
                  <div id="view-foot">
                    <div id="hint">${t('srf-viz.common.drag_pan_wheel_zoom_click')}</div>
                    <srf-viz-scene-controls id="scene-controls"></srf-viz-scene-controls>
                  </div>
                </div>
                <srf-viz-view-panels id="view-panels"></srf-viz-view-panels>
                <srf-viz-mesh-note></srf-viz-mesh-note>
              </div>
            </div>
            <srf-viz-offline-note id="offline-overlay" class="offline-overlay" hidden></srf-viz-offline-note>
          </section>
          <aside id="right">
            <srf-viz-control-panel id="control-panel"></srf-viz-control-panel>
          </aside>
        </main>
        <srf-viz-toast id="toast"></srf-viz-toast>
        <srf-viz-topic-window id="topic-window" class="modal" hidden></srf-viz-topic-window>
      `;
    }

    @subscribeSwcAppMessageBehaviorConnectedDone(LANG_CHANGED)
    @attribute('#left-resizer', 'aria-label', { valueKey: 'left' })
    @attribute('#right-resizer', 'aria-label', { valueKey: 'right' })
    renderLang() {
      return { left: tr('srf-viz.index.width_of_the_left_side'), right: tr('srf-viz.index.width_of_the_right_side') };
    }

    /** a long touch on a button is a press: no menu, nothing selected */
    @eventContextmenuDocument
    onMenu(event: Event) { if ((event.target as Element).closest?.('button, .view-tab, .view-tool, .btn-row')) event.preventDefault(); }

    @eventDocument('selectstart')
    onSelect(event: Event) { if ((event.target as Element).closest?.('button, .btn-row')) event.preventDefault(); }
  }

  return tagName;
};

export const pageFactories = [viewerPageFactory];
