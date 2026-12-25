// <srf-viewer-page>: the whole viewer, the only page (the path never changes, what is chosen goes to the query). Left: displays and topics, middle: the views, right: the panels of the plugins
import { attribute, elementDefine, onConnectedBody, subscribeSwcAppMessageBehaviorConnectedDone, swcAppMessage, type SwcAppMessage } from '@dooboostore/simple-web-component';
import { t } from '../components/shared.ts';
import { GlobalStyle } from '../styles/GlobalStyle.ts';
import { LANG_CHANGED, type Lang } from '../VizAppBody.ts';

const viewerPageFactory = (w: Window) => {
  const tagName = 'srf-viewer-page';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class ViewerPage extends w.HTMLElement {
    @onConnectedBody
    render() {
      return `
        <style>${GlobalStyle}</style>
        <srf-app-header></srf-app-header>
        <main>
          <div id="left-resizer" class="resizer" role="separator"></div>
          <div id="right-resizer" class="resizer" role="separator"></div>
          <aside id="left">
            <section class="panel">
              <h2>${t('Displays', '표시')}</h2>
              <srf-display-list id="displays"></srf-display-list>
            </section>
            <section class="panel" hidden>
              <h2>${t('App topics', '앱 토픽')}</h2>
              <div id="robot-panels"></div>
            </section>
            <section id="topics-section" class="panel grow">
              <h2>${t('Topics', '토픽')}</h2>
              <srf-topic-list id="topics"></srf-topic-list>
            </section>
          </aside>
          <section id="stage">
            <div id="view-panel">
              <srf-view-tabs id="view-tabs"></srf-view-tabs>
              <srf-view-tools id="view-tools"></srf-view-tools>
              <div id="view-body">
                <div id="view-robots" hidden></div>
                <div id="view-map" hidden></div>
                <div id="view-panels"></div>
                <button id="mesh-note" type="button" hidden></button>
              </div>
            </div>
            <div id="offline-overlay" class="offline-overlay" hidden>
              <div class="offline-card">
                <strong>${t('Robot not connected', '로봇 연결 끊김')}</strong>
                <div>${t('The last data was cleared. Waiting for a connection…', '마지막 데이터를 지웠다. 연결을 기다리는 중…')}</div>
              </div>
            </div>
            <div id="hint">${t('drag pan · wheel zoom · click 2D goal', '끌기: 옮기기 · 휠: 확대 · 누르기: 2D 목표')}</div>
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
    renderLang(@swcAppMessage { data }: SwcAppMessage<Lang>) {
      return data === 'ko' ? { left: '왼쪽 너비', right: '오른쪽 너비' } : { left: 'Width of the left side', right: 'Width of the right side' };
    }
  }

  return tagName;
};

export const pageFactories = [viewerPageFactory];
