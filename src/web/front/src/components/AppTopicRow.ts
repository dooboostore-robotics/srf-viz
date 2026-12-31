// <srf-viz-app-topic-row data-topic="name">: a topic of an App: receive it from this App or not, its name, its rate, its kind. A click elsewhere on it: up close (TopicWindow)
import { Inject } from '@dooboostore/simple-boot';
import { elementDefine, eventChangeDelegateLight, eventClickDelegateLight, onConnectedAfter, onConnectedBefore, onConnectedBody, query } from '@dooboostore/simple-web-component';
import type { App } from '../models/App.ts';
import { AppService } from '../services/AppService.ts';
import { AppTopicService } from '../services/AppTopicService.ts';
import { NoticeService } from '../services/NoticeService.ts';
import { TopicDetailService } from '../services/TopicDetailService.ts';
import { say, t } from '../utils/i18n.ts';
import { aboutTopic } from '../utils/topics.ts';

export interface AppTopicRow extends HTMLElement {
  show(app: App, topic: AppTopicService.Topic): void;
}

export default (w: Window) => {
  const tagName = 'srf-viz-app-topic-row';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class AppTopicRowImpl extends w.HTMLElement implements AppTopicRow {
    private apps?: AppService;
    private topics!: AppTopicService;
    private details!: TopicDetailService;
    private notices!: NoticeService;
    private app?: App;
    private topic?: AppTopicService.Topic;
    private asking = false;  // between a click on the box and its answer
    @query('input') private box?: HTMLInputElement;
    @query('.name') private name!: HTMLElement;
    @query('.hz') private hz!: HTMLElement;
    @query('.meta') private meta!: HTMLElement;

    @onConnectedBefore
    take(@Inject({ symbol: AppService.SYMBOL }) apps: AppService, @Inject({ symbol: AppTopicService.SYMBOL }) topics: AppTopicService,
      @Inject({ symbol: TopicDetailService.SYMBOL }) details: TopicDetailService, @Inject({ symbol: NoticeService.SYMBOL }) notices: NoticeService) {
      this.apps = apps;
      this.topics = topics;
      this.details = details;
      this.notices = notices;
    }

    @onConnectedBody
    render() { return '<div class="topic-main"><input type="checkbox"><span class="name"></span><span class="hz"></span><span class="meta"></span></div>'; }

    show(app: App, topic: AppTopicService.Topic) {
      this.app = app;
      this.topic = topic;
      this.refresh();
    }

    @onConnectedAfter
    private refresh() {
      const { app, topic, box } = this;
      if (!app || !topic || !this.apps || !box) return;  // not connected yet: it comes again
      const { name, info, subscribed, onlySubscribed, hz } = topic, label = this.apps.label(app.origin);
      this.classList.toggle('off', !subscribed);
      say(this, onlySubscribed ? t('srf-viz.viewer.subscribed_to_by_but_no', name, label) : info ? '' : t('srf-viz.viewer.not_registered_in_viz_so', name), 'title');
      if (!this.asking) {
        box.checked = subscribed;
        box.disabled = !info;
      }
      say(box, t('srf-viz.viewer.subscribe_receive_this_topic_from', label), 'title');
      this.name.textContent = name;
      this.hz.textContent = hz ? hz.toFixed(1) : '-';
      this.meta.classList.toggle('attention', Boolean(info?.attention));
      this.meta.title = info?.stats || '';  // what this viewer received and dropped, of all the Apps with this topic
      say(this.meta, t((tr) => (info ? aboutTopic(info) : '') + (onlySubscribed ? ` · ${tr('srf-viz.viewer.nobody_publishes_it')}` : '')));
    }

    @eventClickDelegateLight('.topic-main')
    onOpen({ target }: Event) { if (target !== this.box) this.details.open(this.topic!.name); }

    @eventChangeDelegateLight('input')
    async onSubscribe() {
      const box = this.box!, { app, topic } = this, on = box.checked;
      box.disabled = this.asking = true;
      try {
        await this.topics.subscribe(app!, topic!, on);
      } catch (error) {
        box.checked = !on;
        this.notices.show(`topic ${topic!.name}: ${(error as Error).message}`);
      } finally {
        box.disabled = this.asking = false;
      }
    }
  }

  return tagName;
};
