// <srf-viz-topic-window>: one topic up close: its rate, who publishes and subscribes, and its last message
import { ClipBoardUtils } from '@dooboostore/core-web';
import { Inject } from '@dooboostore/simple-boot';
import { attribute, elementDefine, eventChangeDelegateLight, eventClick, eventClickDelegateLight, eventDocument, innerHtml, innerText, onConnectedAfter, onConnectedBefore, onConnectedBody, property, replaceChildren, setInterval, subscribeSwcAppMessageBehaviorConnectedDone, updateClass } from '@dooboostore/simple-web-component';
import { LANG_CHANGED } from '../VizAppBody.ts';
import { AppService } from '../services/AppService.ts';
import { DrawingService } from '../services/DrawingService.ts';
import { NoticeService } from '../services/NoticeService.ts';
import { TopicCatalogService } from '../services/TopicCatalogService.ts';
import { TopicDetailService } from '../services/TopicDetailService.ts';
import { TopicService } from '../services/TopicService.ts';
import { t, tr, type Said, type Words } from '../utils/i18n.ts';
import { kindName } from '../utils/topics.ts';
import { line } from './shared.ts';

/** A message to read. limit = Infinity (to copy): nothing left out but the bytes of images and clouds */
function messageText(value: unknown, limit = 40000): string {
  if (value === undefined) return tr('srf-viz.common.no_message_yet_they_arrive');
  if (value === null) return tr('srf-viz.topic_window.the_browser_cannot_decode_this');
  const { data } = value as { data?: unknown };
  if (typeof data === 'string' && Object.keys(value).length === 1) {  // JSON inside a String topic: opened (diagnostics, states of nodes …)
    try { value = { data: JSON.parse(data) }; } catch { /* as it is */ }
  }
  const text = JSON.stringify(value, (_, v) => {
    if (ArrayBuffer.isView(v)) return `<${(v as Uint8Array).length} bytes>`;  // like to_json (json_bytes)
    if (limit !== Infinity && Array.isArray(v) && v.length > 32) return [...v.slice(0, 32), tr('srf-viz.common.in_total', v.length.toLocaleString())];
    if (limit !== Infinity && typeof v === 'number' && !Number.isInteger(v)) return Number(v.toPrecision(6));
    return v;
  }, 2);
  return text.length > limit ? `${text.slice(0, limit)}\n… ${tr('srf-viz.common.only_the_start_of_characters', text.length.toLocaleString())}` : text;
}

export default (w: Window) => {
  const tagName = 'srf-viz-topic-window';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class TopicWindow extends w.HTMLElement {
    private apps!: AppService;
    private drawing!: DrawingService;
    private notices!: NoticeService;
    private catalog!: TopicCatalogService;
    private details!: TopicDetailService;
    private messages!: TopicService;
    private name = '';
    private detail: TopicDetailService.Detail | undefined;
    private asking = false;
    private paused = false;  // the last message stands still while it is read
    private changing = false;  // between a click on subscribe and its answer
    private drawn = 0;

    @onConnectedBefore
    take(@Inject({ symbol: AppService.SYMBOL }) apps: AppService, @Inject({ symbol: DrawingService.SYMBOL }) drawing: DrawingService, @Inject({ symbol: NoticeService.SYMBOL }) notices: NoticeService,
      @Inject({ symbol: TopicCatalogService.SYMBOL }) catalog: TopicCatalogService, @Inject({ symbol: TopicDetailService.SYMBOL }) details: TopicDetailService, @Inject({ symbol: TopicService.SYMBOL }) messages: TopicService) {
      this.apps = apps;
      this.drawing = drawing;
      this.notices = notices;
      this.catalog = catalog;
      this.details = details;
      this.messages = messages;
    }

    @onConnectedBody
    render() {
      const row = (label: Said, value: string) => `<div class="topic-modal-row registered">${label}<span class="${value}"></span></div>`;
      return `
        <style>
          srf-viz-topic-window .unregistered .registered, srf-viz-topic-window .modal-body:not(.unregistered) .not-registered { display: none; }
        </style>
        <div class="modal-card" role="dialog" aria-modal="true" aria-labelledby="topic-modal-title">
          <div class="modal-head">
            <div id="topic-modal-title" class="title"></div>
            <button class="modal-close" type="button">×</button>
          </div>
          <div class="modal-body">
            <div class="topic-modal-name"></div>
            <div class="topic-modal-row not-registered"><span>viz</span>${t('srf-viz.topic_window.not_registered_not_received')}</div>
            ${row(t('srf-viz.topic_window.kind'), 'kind')}
            ${row(t('srf-viz.topic_window.source'), 'source')}
            ${row('<span>viz qos</span>', 'qos')}
            ${row(t('srf-viz.common.subscribed'), 'on')}
            ${row(t('srf-viz.topic_window.rate'), 'rate')}
            ${row(t('srf-viz.topic_window.received'), 'count')}
            ${row(t('srf-viz.topic_window.queue'), 'queue')}
            <label class="topic-modal-toggle registered"><input class="subscribe" type="checkbox">${t('srf-viz.common.subscribed')}</label>
            <div class="topic-modal-endpoints"></div>
            <label class="topic-modal-toggle registered">${t('srf-viz.topic_window.last_message')}<input class="pause" type="checkbox">${t('srf-viz.common.pause')}<button class="topic-modal-copy" type="button">${t('srf-viz.common.copy')}</button></label>
            <pre class="topic-modal-echo registered"></pre>
          </div>
        </div>
      `;
    }

    @subscribeSwcAppMessageBehaviorConnectedDone(LANG_CHANGED)
    @attribute('.modal-close', 'aria-label', { valueKey: 'close' })
    @attribute('.topic-modal-copy', 'title', { valueKey: 'copy' })
    renderLang() { return { close: tr('srf-viz.topic_window.close'), copy: tr('srf-viz.common.copy_the_whole_last_message') }; }

    @onConnectedAfter
    start() {
      this.details.opened.subscribe((name) => this.open(name));
      this.catalog.changes.subscribe(() => this.refresh());
      this.apps.counted.subscribe(() => this.arrived(this.name));
      this.messages.messages.subscribe(({ topic }) => this.arrived(topic));
      this.messages.receivings.subscribe((topic) => this.arrived(topic));
    }

    private open(name: string) {
      this.name = name;
      this.detail = undefined;
      this.paused = false;
      this.hidden = false;
      this.ask();
      this.refresh();
    }

    @eventClickDelegateLight('.modal-close')
    close() {
      this.name = '';
      this.hidden = true;
    }

    /** beside the card */
    @eventClick
    onBackdrop(event: Event) { if (event.target === this) this.close(); }

    @eventDocument('keydown')
    onKey(event: KeyboardEvent) { if (event.key === 'Escape') this.close(); }

    private refresh() {
      if (!this.name) return;
      this.showDetail();
      this.showMessage();
      this.showTopic();
      this.showSubscribed();
      this.showPaused();
    }

    private arrived(name: string) {
      if (!name || name !== this.name || performance.now() - this.drawn < 500) return;
      this.drawn = performance.now();
      this.refresh();
    }

    @innerText('.title', { valueKey: 'name' })
    @innerText('.topic-modal-name', { valueKey: 'name' })
    @updateClass('.modal-body', { root: 'auto', valueKey: 'classes' })
    @innerText('.kind', { valueKey: 'kind' })
    @innerText('.source', { valueKey: 'source' })
    @innerText('.qos', { valueKey: 'qos' })
    @innerHtml('.on', { valueKey: 'on' })
    @innerText('.rate', { valueKey: 'rate' })
    @innerText('.count', { valueKey: 'count' })
    @innerText('.queue', { valueKey: 'queue' })
    private showTopic() {
      const { name } = this, topic = this.catalog.get(name), stats = this.apps.everyone.stats.get(name);
      return {
        name, classes: { unregistered: !topic },
        kind: topic && `${kindName(topic.kind)} (${topic.kind})`,
        source: topic?.source || 'core',
        qos: topic?.qos || 'default',
        on: String(topic?.subscribed ? t('srf-viz.common.on') : t('srf-viz.common.off')),
        rate: stats?.hz ? `${stats.hz.toFixed(1)} Hz` : '-',
        count: String(stats?.count ?? 0),
        queue: topic?.stats || '-',
      };
    }

    @property('.subscribe', 'checked')
    private showSubscribed() { return this.changing ? undefined : Boolean(this.catalog.get(this.name)?.subscribed); }

    @property('.pause', 'checked')
    private showPaused() { return this.paused; }

    @setInterval(500)
    @innerText('.topic-modal-echo')
    showMessage() { return this.name && !this.paused ? messageText(this.message()) : undefined; }

    /** the last one. null: the browser cannot decode it */
    private message() { return this.drawing.state().latest.get(this.name); }

    @eventChangeDelegateLight('.pause')
    onPause(event: Event) { this.paused = (event.target as HTMLInputElement).checked; }

    @eventChangeDelegateLight('.subscribe')
    async onSubscribe(event: Event) {
      const box = event.target as HTMLInputElement, { name } = this;
      box.disabled = this.changing = true;  // the answer is not here yet: the box stays as it was clicked
      try {
        await this.catalog.subscribe(name, box.checked);
      } catch (error) {
        this.notices.show(`topic ${name}: ${(error as Error).message}`);
      } finally {
        box.disabled = this.changing = false;
      }
      this.refresh();
    }

    @eventClickDelegateLight('.topic-modal-copy')
    async onCopy(event: Event) {
      event.preventDefault();  // inside the label of the pause box
      const { name } = this, ok = await ClipBoardUtils.writeText(messageText(this.message(), Infinity), w).then(() => true, () => false);
      this.notices.show(ok ? t('srf-viz.topic_window.message_copied', name) : t('srf-viz.topic_window.copying_failed'), 4000, ok);
    }

    /** who publishes and subscribes: when the window opens and every 5 s while it is open */
    @setInterval(5000)
    async ask() {
      const name = this.name;
      if (!name || this.asking) return;
      this.asking = true;
      try {
        const detail = await this.details.ask(name);
        if (this.name === name) this.detail = detail;
      } catch { /* asked again next time */ } finally {
        this.asking = false;
      }
      if (this.name && this.name !== name) this.ask();  // another topic was opened meanwhile
      else this.showDetail();
    }

    @replaceChildren('.topic-modal-endpoints')
    private showDetail() {
      if (!this.detail) return line('endpoint-note', t('srf-viz.common.asking_for_publishers_and_subscribers'));
      const { type, publishers, subscriptions, unknown } = this.detail;
      const part = (title: Words, list: TopicDetailService.Endpoint[]) => [
        line('endpoint-title', title),
        ...list.flatMap((end) => [
          line('endpoint-who', line('', end.app), line('', end.node), line('', end.node_class)),
          line('endpoint-note', end.qos),
          ...(end.stats ? [line(end.attention ? 'endpoint-note attention' : 'endpoint-note', end.stats)] : []),
        ]),
      ];
      return [
        line('endpoint-note', `type ${type || '?'}`),
        ...part(t('srf-viz.topic_window.publishers_app_node_class', publishers.length), publishers),
        ...part(t('srf-viz.topic_window.subscribers_app_node_class', subscriptions.length), subscriptions),
        ...unknown.map((app) => line('endpoint-note attention',
          t('srf-viz.common.no_answer_from_its_publishers', app))),
      ];
    }
  }

  return tagName;
};
