// <srf-viz-viewer-page>: the whole viewer, the only page (the path never changes, what is chosen goes to the query). Left: topics, middle: the views, right: the panels of the plugins
import { Inject } from '@dooboostore/simple-boot';
import { attribute, elementDefine, eventContextmenuDocument, eventDocument, onConnectedBefore, onConnectedBody, subscribeSwcAppMessageBehaviorConnectedDone } from '@dooboostore/simple-web-component';
import { LanguageService } from '../services/LanguageService.ts';
import { TargetService } from '../services/TargetService.ts';
import { globalStyle } from '../styles/GlobalStyle.ts';
import { LANG_CHANGED } from '../VizAppBody.ts';
import { t, tr } from '../utils/i18n.ts';

// Where a press is no use of a robot: the header, the left side, the tabs. What a panel opens on <body> is not in this list, so it counts
const IDLE = 'srf-viz-app-header, srf-viz-target-menu, #left, .resizer, #view-tabs, .view-add-menu, #control-panel-tabs, #topic-window';
const ALONE = ['Control', 'Alt', 'AltGraph', 'Meta', 'Shift', 'Tab'];

const viewerPageFactory = (w: Window) => {
  const tagName = 'srf-viz-viewer-page';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class ViewerPage extends w.HTMLElement {
    private languages!: LanguageService;
    private targets!: TargetService;
    private readonly held = new Set<string>();

    @onConnectedBefore
    take(@Inject({ symbol: LanguageService.SYMBOL }) languages: LanguageService, @Inject({ symbol: TargetService.SYMBOL }) targets: TargetService) {
      this.languages = languages;
      this.targets = targets;
    }

    @onConnectedBody
    render() {
      return `
        <style>${globalStyle(this.languages.languages())}</style>
        <srf-viz-app-header></srf-viz-app-header>
        <main>
          <srf-viz-splitter id="left-resizer" class="resizer" role="separator" data-side="left"></srf-viz-splitter>
          <srf-viz-splitter id="right-resizer" class="resizer" role="separator" data-side="right"></srf-viz-splitter>
          <aside id="left">
            <srf-viz-app-panels class="panel"></srf-viz-app-panels>
            <srf-viz-topic-list class="panel grow"></srf-viz-topic-list>
          </aside>
          <section id="stage">
            <div id="view-panel">
              <srf-viz-view-tabs id="view-tabs"></srf-viz-view-tabs>
              <srf-viz-view-tools id="view-tools"></srf-viz-view-tools>
              <div id="view-body">
                <div id="view-over">
                  <div id="view-boxes">
                    <srf-viz-view-apps id="view-apps" hidden></srf-viz-view-apps>
                    <srf-viz-view-map id="view-map" hidden></srf-viz-view-map>
                  </div>
                  <div id="view-foot">
                    <srf-viz-view-hint id="hint"></srf-viz-view-hint>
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

    // Here and not at each command: the panels send in many ways, and a new one could not forget it. The release too: an App can come between the two, and most commands go out with the release
    @eventDocument('pointerdown', { capture: true })
    @eventDocument('pointerup', { capture: true })
    @eventDocument('wheel', { capture: true, passive: true })
    onUse({ target }: Event) { if (!(target as Element).closest?.(IDLE)) this.targets.commanded(); }

    /** wherever the focus is: panels hear their keys everywhere. A release counts when its press did: that of Ctrl often comes before that of the key */
    @eventDocument('keydown', { capture: true })
    @eventDocument('keyup', { capture: true })
    onKey({ type, target, key, code, ctrlKey, altKey, metaKey }: KeyboardEvent) {
      if (type === 'keyup') { if (!this.held.delete(code)) return; }
      else if (ctrlKey || altKey || metaKey || ALONE.includes(key) || (target as Element).closest?.(IDLE)) return;
      else this.held.add(code);
      this.targets.commanded();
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
