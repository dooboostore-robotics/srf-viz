// <srf-viewer-page>: the whole viewer. Left: displays and topics, middle: the views, right: the panels of the plugins
import { elementDefine, onConnectedBody } from '@dooboostore/simple-web-component';
import { tr } from '../../utils/i18n.ts';

export default (w: Window) => {
  const tagName = 'srf-viewer-page';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class ViewerPage extends w.HTMLElement {
    @onConnectedBody
    render() {
      return `
        <srf-app-header></srf-app-header>
        <main>
          <div id="left-resizer" class="resizer" role="separator" aria-label="${tr('Width of the left side')}"></div>
          <div id="right-resizer" class="resizer" role="separator" aria-label="${tr('Width of the right side')}"></div>
          <aside id="left">
            <section class="panel">
              <h2>${tr('Displays')}</h2>
              <srf-display-list id="displays" class="displays"></srf-display-list>
            </section>
            <section class="panel" hidden>
              <h2>${tr('App topics')}</h2>
              <div id="robot-panels"></div>
            </section>
            <section id="topics-section" class="panel grow">
              <h2>${tr('Topics')}</h2>
              <srf-topic-list id="topics" class="topics"></srf-topic-list>
            </section>
          </aside>
          <section id="stage">
            <div id="view-panel">
              <srf-view-tabs id="view-tabs"></srf-view-tabs>
              <srf-view-tools id="view-tools"><div class="view-tool-group" data-group="scene" hidden><button id="fit" class="view-tool" type="button" title="${tr('Fit all into the view')}">${tr('Fit')}</button><label class="view-tool view-follow" title="${tr('Follow the reference robot ★ (F key; Q/Z: drive speed)')}"><input id="follow" type="checkbox" checked> <span>${tr('follow (F)')}</span></label></div></srf-view-tools>
              <div id="view-body">
                <div id="view-robots" hidden></div>
                <div id="view-map" hidden></div>
                <div id="view-panels"></div>
                <button id="mesh-note" type="button" hidden></button>
              </div>
            </div>
            <div id="offline-overlay" class="offline-overlay" hidden>
              <div class="offline-card">
                <strong>${tr('Robot not connected')}</strong>
                <span>${tr('The last data was cleared. Waiting for a connection…')}</span>
              </div>
            </div>
            <div id="hint">${tr('drag pan · wheel zoom · click 2D goal')}</div>
          </section>
          <aside id="right">
            <div id="control-panel">
              <div id="control-panel-tabs"></div>
              <div id="control-panel-panels"></div>
            </div>
          </aside>
        </main>
        <srf-toast id="toast" class="toast"></srf-toast>
        <srf-topic-window id="topic-window" class="modal" hidden></srf-topic-window>
      `;
    }
  }

  return tagName;
};
