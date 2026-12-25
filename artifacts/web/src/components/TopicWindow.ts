// <srf-topic-window>: one topic up close: its rate, who publishes and subscribes, and its last message
import { ClipBoardUtils } from '@dooboostore/core-web';
import { attribute, elementDefine, eventChangeDelegateLight, eventClick, eventClickDelegateLight, eventDocument, innerHtml, innerText, onConnectedBody, property, replaceChildren, setInterval, subscribeSwcAppMessageBehaviorConnectedDone, swcAppMessage, updateClass, type SwcAppMessage } from '@dooboostore/simple-web-component';
import { LANG_CHANGED, type Lang } from '../VizAppBody.ts';
import { line, t, tText } from './shared.ts';

export interface Topic { name: string; kind: number; source?: string; qos?: string; subscribed?: boolean; stats?: string; attention?: boolean }
interface Endpoint { app: string; node: string; node_class: string; qos: string; stats?: string; attention?: boolean }
export interface TopicDetail { type?: string; publishers: Endpoint[]; subscriptions: Endpoint[]; unknown: string[] }

/** What the window asks of the page (pages/viewer/viewer.js) */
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
  toast(text: string, ok?: boolean): void;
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
function messageText(value: unknown, lang: Lang, limit = 40000): string {
  const say = (en: string, ko: string) => (lang === 'ko' ? ko : en);  // one plain text, also for the clipboard: no pair of elements
  if (value === undefined) return say('(no message yet: they arrive while subscribed is on)', '(아직 받은 메시지가 없다. subscribed를 켜야 온다)');
  if (value === null) return say('(the browser cannot decode this type)', '(브라우저가 이 타입을 풀지 못한다)');
  const { data } = value as { data?: unknown };
  if (typeof data === 'string' && Object.keys(value).length === 1) {  // JSON inside a String topic: opened (diagnostics, states of nodes …)
    try { value = { data: JSON.parse(data) }; } catch { /* as it is */ }
  }
  const text = JSON.stringify(value, (_, v) => {
    if (ArrayBuffer.isView(v)) return `<${(v as Uint8Array).length} bytes>`;  // like to_json (json_bytes)
    if (limit !== Infinity && Array.isArray(v) && v.length > 32) return [...v.slice(0, 32), say(`… ${v.length.toLocaleString()} in total`, `… 모두 ${v.length.toLocaleString()}개`)];
    if (limit !== Infinity && typeof v === 'number' && !Number.isInteger(v)) return Number(v.toPrecision(6));
    return v;
  }, 2);
  return text.length > limit ? `${text.slice(0, limit)}\n… ${say(`(only the start of ${text.length.toLocaleString()} characters)`, `(모두 ${text.length.toLocaleString()}자, 여기는 앞부분만)`)}` : text;
}

export default (w: Window) => {
  const tagName = 'srf-topic-window';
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
    private now: Lang = 'en';

    @onConnectedBody
    render() {
      const row = (label: string, value: string) => `<div class="topic-modal-row registered">${label}<span class="${value}"></span></div>`;
      return `
        <style>
          srf-topic-window .unregistered .registered, srf-topic-window .modal-body:not(.unregistered) .not-registered { display: none; }
        </style>
        <div class="modal-card" role="dialog" aria-modal="true" aria-labelledby="topic-modal-title">
          <div class="modal-head">
            <div id="topic-modal-title" class="title"></div>
            <button class="modal-close" type="button">×</button>
          </div>
          <div class="modal-body">
            <div class="topic-modal-name"></div>
            <div class="topic-modal-row not-registered"><span>viz</span>${t('not registered, not received', '등록되지 않아 받지 않는다')}</div>
            ${row(t('kind', '종류'), 'kind')}
            ${row(t('source', '낸 곳'), 'source')}
            ${row('<span>viz qos</span>', 'qos')}
            ${row(t('subscribed', '구독'), 'on')}
            ${row(t('rate', '빠르기'), 'rate')}
            ${row(t('received', '받은 수'), 'count')}
            ${row(t('queue', '큐'), 'queue')}
            <label class="topic-modal-toggle registered"><input class="subscribe" type="checkbox">${t('subscribed', '구독')}</label>
            <div class="topic-modal-endpoints"></div>
            <label class="topic-modal-toggle registered">${t('Last message ·', '마지막 메시지 ·')}<input class="pause" type="checkbox">${t('Pause', '멈춤')}<button class="topic-modal-copy" type="button">${t('Copy', '복사')}</button></label>
            <pre class="topic-modal-echo registered"></pre>
          </div>
        </div>
      `;
    }

    @subscribeSwcAppMessageBehaviorConnectedDone(LANG_CHANGED)
    @attribute('.modal-close', 'aria-label', { valueKey: 'close' })
    @attribute('.topic-modal-copy', 'title', { valueKey: 'copy' })
    renderLang(@swcAppMessage { data = 'en' }: SwcAppMessage<Lang>) {
      this.now = data;
      return data === 'ko'
        ? { close: '닫기', copy: '마지막 메시지 전체를 복사한다 (화면에서 잘린 뒷부분까지)' }
        : { close: 'Close', copy: 'Copy the whole last message, also the part cut off here' };
    }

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
        on: topic?.subscribed ? t('on', '켜짐') : t('off', '꺼짐'),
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
    showMessage() { return this.name && !this.paused ? messageText(this.page.message(this.name), this.now) : undefined; }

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
      const { name, now } = this, ok = await ClipBoardUtils.writeText(messageText(this.page.message(name), now, Infinity), w).then(() => true, () => false);
      const said = now === 'ko' ? { ok: `메시지를 복사했다: ${name}`, failed: '복사하지 못했다' } : { ok: `Message copied: ${name}`, failed: 'Copying failed' };
      this.page.toast(ok ? said.ok : said.failed, ok);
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
      if (!this.detail) return line('endpoint-note', ...tText('Asking for publishers and subscribers…', '발행자와 구독자를 묻는 중…'));
      const { type, publishers, subscriptions, unknown } = this.detail;
      const part = (en: string, ko: string, list: Endpoint[]) => [
        line('endpoint-title', ...tText(`${en} (${list.length}) app · node · class`, `${ko} (${list.length}) 앱 · 노드 · 클래스`)),
        ...list.flatMap((end) => [
          line('endpoint-who', line('', end.app), line('', end.node), line('', end.node_class)),
          line('endpoint-note', end.qos),
          ...(end.stats ? [line(end.attention ? 'endpoint-note attention' : 'endpoint-note', end.stats)] : []),
        ]),
      ];
      return [
        line('endpoint-note', `type ${type || '?'}`),
        ...part('Publishers', '발행자', publishers),
        ...part('Subscribers', '구독자', subscriptions),
        ...unknown.map((app) => line('endpoint-note attention',
          ...tText(`? no answer from ${app}: its publishers and subscribers are unknown`, `? 답하지 않은 앱: ${app}. 그 앱의 발행자와 구독자는 알 수 없다`))),
      ];
    }
  }

  return tagName;
};
