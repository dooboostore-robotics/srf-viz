// <srf-viz-topic-list class="panel grow">: on the left, the topics that are not shown under an App (AppPanels): receive it or not, its name, its rate, its kind. Without Apps: all the topics of this viewer
import { Inject } from '@dooboostore/simple-boot';
import { attribute, createElement, elementDefine, eventChangeDelegateLight, eventClickDelegateLight, onConnectedAfter, onConnectedBefore, onConnectedBody, query, setInterval, subscribeSwcAppMessageBehaviorConnectedDone } from '@dooboostore/simple-web-component';
import { LANG_CHANGED } from '../VizAppBody.ts';
import { AppService } from '../services/AppService.ts';
import { AppTopicService } from '../services/AppTopicService.ts';
import { NoticeService } from '../services/NoticeService.ts';
import { TopicCatalogService } from '../services/TopicCatalogService.ts';
import { TopicDetailService } from '../services/TopicDetailService.ts';
import { TopicService } from '../services/TopicService.ts';
import { arrange } from '../utils/children.ts';
import { makeCollapsible } from '../utils/collapsible.ts';
import { say, t, tr } from '../utils/i18n.ts';
import { aboutTopic } from '../utils/topics.ts';

export default (w: Window) => {
  const tagName = 'srf-viz-topic-list';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class TopicList extends w.HTMLElement {
    private apps!: AppService;
    private appTopics!: AppTopicService;
    private catalog!: TopicCatalogService;
    private details!: TopicDetailService;
    private messages!: TopicService;
    private notices!: NoticeService;
    private rows = new Map<string, HTMLElement>();
    private tip = '';
    @query('h2') private heading!: HTMLElement;
    @query('.topics') private lines!: HTMLElement;

    @onConnectedBefore
    take(@Inject({ symbol: AppService.SYMBOL }) apps: AppService, @Inject({ symbol: AppTopicService.SYMBOL }) appTopics: AppTopicService, @Inject({ symbol: TopicCatalogService.SYMBOL }) catalog: TopicCatalogService,
      @Inject({ symbol: TopicDetailService.SYMBOL }) details: TopicDetailService, @Inject({ symbol: TopicService.SYMBOL }) messages: TopicService, @Inject({ symbol: NoticeService.SYMBOL }) notices: NoticeService) {
      this.apps = apps;
      this.appTopics = appTopics;
      this.catalog = catalog;
      this.details = details;
      this.messages = messages;
      this.notices = notices;
    }

    @onConnectedBody
    render() { return `<h2>${t('srf-viz.common.topics')}</h2><div class="topics"></div>`; }

    @onConnectedAfter
    start() {
      makeCollapsible(this);
      this.catalog.changes.subscribe(() => this.fill());
      this.apps.added.subscribe(() => this.sort());
      this.apps.introduced.subscribe(() => this.sort());
      this.apps.cleared.subscribe(() => this.fill());
      this.apps.counted.subscribe(() => { for (const name of this.rows.keys()) this.showRate(name); });
      this.messages.messages.subscribe(({ topic }) => this.showRate(topic));
      this.messages.receivings.subscribe((topic) => this.showRate(topic));
      this.fill();
    }

    @subscribeSwcAppMessageBehaviorConnectedDone(LANG_CHANGED)
    @attribute((list: HTMLElement) => [...list.querySelectorAll('input')], 'title', { valueKey: 'box' })
    renderLang() { return { box: this.tip = tr('srf-viz.common.subscribe_on_or_off') }; }

    private fill() {
      const topics = this.catalog.all().sort((a, b) => a.name.localeCompare(b.name));
      const rows = arrange<HTMLElement>(this.lines, topics.map(({ name }) => name), ({ dataset }) => dataset.topic, (name) => this.row(name));
      this.rows = new Map(rows.map((row) => [row.dataset.topic!, row]));
      topics.forEach((topic, i) => this.write(rows[i], topic));
      this.sort();
    }

    /** which of them are here, which under their App */
    @setInterval(1000)
    sort() {
      const elsewhere = this.appTopics.shown(), any = this.apps.size() > 0;
      let left = 0;
      for (const [name, row] of this.rows) if (!(row.hidden = elsewhere.has(name))) ++left;
      this.hidden = any && !left;
      say(this.heading, any ? t('srf-viz.viewer.topics_nobody_publishes_them') : t('srf-viz.common.topics'));
      say(this, any ? t('srf-viz.viewer.topics_the_viz_plugins_wait') : '', 'title');
    }

    private row(name: string) {
      const row = createElement<HTMLElement>(w, 'div', { attrs: { class: 'topic', 'data-topic': name }, innerHtml: '<div class="topic-main"><input type="checkbox"><span class="name"></span><span class="hz"></span><span class="meta"></span></div>' });
      const label = row.querySelector<HTMLElement>('.name')!;
      row.querySelector('input')!.title = this.tip;
      label.title = label.textContent = name;
      return row;
    }

    private write(row: HTMLElement, topic: TopicCatalogService.Info) {
      const about = aboutTopic(topic), box = row.querySelector('input')!, meta = row.querySelector('.meta')!;
      row.classList.toggle('off', !topic.subscribed);
      row.title = `${topic.name}\n${about} · ${topic.qos || 'default'}${topic.stats ? `\n${topic.stats}` : ''}`;
      if (!box.disabled) box.checked = Boolean(topic.subscribed);  // disabled: the person just clicked it and the answer is not here yet
      meta.textContent = about;
      meta.classList.toggle('attention', Boolean(topic.attention));
      this.showRate(topic.name);
    }

    /** called for every message */
    private showRate(name: string) {
      const node = this.rows.get(name)?.querySelector<HTMLElement>('.hz'), hz = this.apps.everyone.stats.get(name)?.hz;
      if (node) say(node, this.messages.receivingText(name) || (hz ? hz.toFixed(1) : '-'));
    }

    private nameOf(event: Event) { return (event.target as HTMLElement).closest<HTMLElement>('.topic')!.dataset.topic!; }

    @eventClickDelegateLight('.topic-main')
    onOpen(event: Event) { if ((event.target as Element).localName !== 'input') this.details.open(this.nameOf(event)); }

    @eventChangeDelegateLight('input')
    async onSubscribe(event: Event) {
      const box = event.target as HTMLInputElement, name = this.nameOf(event), on = box.checked;
      box.disabled = true;
      try {
        await this.catalog.subscribe(name, on);
      } catch (error) {
        box.checked = !on;
        this.notices.show(`topic ${name}: ${(error as Error).message}`);
      } finally {
        box.disabled = false;
      }
    }
  }

  return tagName;
};
