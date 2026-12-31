// <srf-viz-topic-window>: one topic up close: its rate, who publishes and subscribes, and its last message
import { ClipBoardUtils } from '@dooboostore/core-web';
import { attribute, elementDefine, eventChangeDelegateLight, eventClick, eventClickDelegateLight, eventDocument, innerHtml, innerText, onConnectedBody, property, replaceChildren, setInterval, subscribeSwcAppMessageBehaviorConnectedDone, updateClass } from '@dooboostore/simple-web-component';
import { LANG_CHANGED } from '../VizAppBody.ts';
import { t, tr, type Said, type Words } from '../utils/i18n.ts';
import { line } from './shared.ts';

export interface Topic { name: string; kind: number; source?: string; qos?: string; subscribed?: boolean; stats?: string; attention?: boolean }
interface Endpoint { app: string; node: string; node_class: string; qos: string; stats?: string; attention?: boolean }
export interface TopicDetail { type?: string; publishers: Endpoint[]; subscriptions: Endpoint[]; unknown: string[] }

/** What the window asks of the page (utils/viewer.js) */
export interface TopicPage {
  /** undefined: not registered in this viewer, so only who publishes and subscribes is known */
  topic(name: string): Topic | undefined;
  kindName(kind: number): string | number;
  stats(name: string): { hz?: number; count: number } | undefined;
  /** the last one. null: the browser cannot decode it */
  message(name: string): unknown;
  detail(name: string): Promise<TopicDetail>;
  subscribe(name: string, on: boolean): Promise<unknown>;
  /** ok: something worked (green), else it did not (red) */
  toast(text: Said, ok?: boolean): void;
}

export interface TopicWindow extends HTMLElement {
  page: TopicPage;
  open(name: string): void;
  /** the list of topics changed */
  refresh(): void;
  /** a message of this topic came */
  arrived(name: string): void;
}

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
  class TopicWindowImpl extends w.HTMLElement implements TopicWindow {
    page!: TopicPage;
    private name = '';
    private detail: TopicDetail | undefined;
    private asking = false;
    private paused = false;  // the last message stands still while it is read
    private changing = false;  // between a click on subscribe and its answer
    private drawn = 0;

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

    open(name: string) {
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

    refresh() {
      if (!this.name) return;
      this.showDetail();
      this.showMessage();
      this.showTopic();
      this.showSubscribed();
      this.showPaused();
    }

    arrived(name: string) {
      if (name !== this.name || performance.now() - this.drawn < 500) return;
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
      const { name } = this, topic = this.page.topic(name), stats = this.page.stats(name);
      return {
        name, classes: { unregistered: !topic },
        kind: topic && `${this.page.kindName(topic.kind)} (${topic.kind})`,
        source: topic?.source || 'core',
        qos: topic?.qos || 'default',
        on: String(topic?.subscribed ? t('srf-viz.common.on') : t('srf-viz.common.off')),
        rate: stats?.hz ? `${stats.hz.toFixed(1)} Hz` : '-',
        count: String(stats?.count ?? 0),
        queue: topic?.stats || '-',
      };
    }

    @property('.subscribe', 'checked')
    private showSubscribed() { return this.changing ? undefined : Boolean(this.page.topic(this.name)?.subscribed); }

    @property('.pause', 'checked')
    private showPaused() { return this.paused; }

    @setInterval(500)
    @innerText('.topic-modal-echo')
    showMessage() { return this.name && !this.paused ? messageText(this.page.message(this.name)) : undefined; }

    @eventChangeDelegateLight('.pause')
    onPause(event: Event) { this.paused = (event.target as HTMLInputElement).checked; }

    @eventChangeDelegateLight('.subscribe')
    async onSubscribe(event: Event) {
      const box = event.target as HTMLInputElement, { name } = this;
      box.disabled = this.changing = true;  // the answer is not here yet: the box stays as it was clicked
      try {
        await this.page.subscribe(name, box.checked);
      } catch (error) {
        this.page.toast(`topic ${name}: ${(error as Error).message}`);
      } finally {
        box.disabled = this.changing = false;
      }
      this.refresh();
    }

    @eventClickDelegateLight('.topic-modal-copy')
    async onCopy(event: Event) {
      event.preventDefault();  // inside the label of the pause box
      const { name } = this, ok = await ClipBoardUtils.writeText(messageText(this.page.message(name), Infinity), w).then(() => true, () => false);
      this.page.toast(ok ? t('srf-viz.topic_window.message_copied', name) : t('srf-viz.topic_window.copying_failed'), ok);
    }

    /** who publishes and subscribes: when the window opens and every 5 s while it is open */
    @setInterval(5000)
    async ask() {
      const name = this.name;
      if (!name || this.asking) return;
      this.asking = true;
      try {
        const detail = await this.page.detail(name);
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
      const part = (title: Words, list: Endpoint[]) => [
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
