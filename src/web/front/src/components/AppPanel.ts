// <srf-viz-app-panel data-origin="name#id">: a target on the left: drawn or not, connected or not, its name. Unfolded: the displays without a topic of their own, and its topics
import { Inject } from '@dooboostore/simple-boot';
import { createElement, elementDefine, eventChangeDelegateLight, onConnectedAfter, onConnectedBefore, onConnectedBody, query } from '@dooboostore/simple-web-component';
import { AppService } from '../services/AppService.ts';
import { AppTopicService } from '../services/AppTopicService.ts';
import { DisplayService } from '../services/DisplayService.ts';
import { arrange } from '../utils/children.ts';
import { say, t } from '../utils/i18n.ts';
import type { AppTopicRow } from './AppTopicRow.ts';

export interface AppPanel extends HTMLElement {
  refresh(): void;
}

export default (w: Window) => {
  const tagName = 'srf-viz-app-panel';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class AppPanelImpl extends w.HTMLElement implements AppPanel {
    private apps?: AppService;
    private topics!: AppTopicService;
    private displays!: DisplayService;
    @query('details') private details?: HTMLDetailsElement;
    @query('summary input') private visible!: HTMLInputElement;
    @query('.dot') private dot!: HTMLElement;
    @query('.app-name') private name!: HTMLElement;
    @query('.app-displays') private switches!: HTMLElement;
    @query('.app-topic-rows') private rows!: HTMLElement;

    @onConnectedBefore
    take(@Inject({ symbol: AppService.SYMBOL }) apps: AppService, @Inject({ symbol: AppTopicService.SYMBOL }) topics: AppTopicService, @Inject({ symbol: DisplayService.SYMBOL }) displays: DisplayService) {
      this.apps = apps;
      this.topics = topics;
      this.displays = displays;
    }

    @onConnectedBody
    render() {
      return `
        <details class="app-panel" open>
          <summary><input type="checkbox"><span class="dot"></span><span class="app-name"></span></summary>
          <div class="displays app-displays"></div>
          <div class="app-topics">
            <div class="app-topic-legend"><span>${t('srf-viz.viewer.sub')}</span><span>${t('srf-viz.common.topic')}</span><span>Hz</span></div>
            <div class="app-topic-rows"></div>
          </div>
        </details>
      `;
    }

    @onConnectedAfter
    start() {
      const [box, topic, rate] = this.querySelectorAll<HTMLElement>('.app-topic-legend > span');
      say(box, t('srf-viz.viewer.receive_this_topic_from_this'), 'title');
      say(topic, t('srf-viz.viewer.topics_this_app_publishes'), 'title');
      say(rate, t('srf-viz.viewer.rate_received_from_this_app'), 'title');
      say(this.visible, t('srf-viz.viewer.draw_this_robot_in_2d'), 'title');
      this.details!.dataset.app = this.name.title = this.dataset.origin!;
      this.refresh();
    }

    refresh() {
      const app = this.apps?.get(this.dataset.origin!);
      if (!app || !this.details) return;  // not connected yet: it comes again
      this.visible.checked = app.visible;
      this.dot.className = `dot ${app.live() ? 'on' : 'off'}`;
      this.name.textContent = this.apps!.label(app.origin);
      const labels = new Map(this.displays.all().filter(({ topics }) => !topics?.length).map(({ key, label }) => [key, label]));  // the others are in the tool bar and in ViewApps
      for (const line of arrange<HTMLElement>(this.switches, [...labels.keys()], ({ dataset }) => dataset.display, (key) => {
        const made = createElement<HTMLLabelElement>(w, 'label', { attrs: { 'data-display': key }, innerHtml: '<input type="checkbox"><span></span>' });
        say(made.lastElementChild as HTMLElement, labels.get(key)!);
        return made;
      })) line.querySelector('input')!.checked = app.settings[line.dataset.display!] !== false;
      if (!this.details.open) return;
      const topics = this.topics.of(app);
      arrange<AppTopicRow>(this.rows, topics.map(({ name }) => name), ({ dataset }) => dataset.topic, (name) => createElement<AppTopicRow>(w, 'srf-viz-app-topic-row', { attrs: { class: 'topic app-topic', 'data-topic': name } }))
        .forEach((row, i) => row.show(app, topics[i]));
    }

    @eventChangeDelegateLight('summary input')
    onVisible() {
      const app = this.apps!.get(this.dataset.origin!);
      if (app) this.apps!.setVisible(app, this.visible.checked);
    }

    @eventChangeDelegateLight('.app-displays input')
    onDisplay(event: Event) {
      const box = event.target as HTMLInputElement, app = this.apps!.get(this.dataset.origin!);
      if (app) this.apps!.setDisplays(app, [box.closest<HTMLElement>('label')!.dataset.display!], box.checked);
    }
  }

  return tagName;
};
