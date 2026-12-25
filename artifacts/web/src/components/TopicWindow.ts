// <srf-topic-window>: one topic up close: its rate, who publishes and subscribes, and its last message
import { elementDefine, eventClickDelegateLight, onConnectedBodyLight, query, replaceChildren } from '@dooboostore/simple-web-component';
import { tr } from '../utils/i18n.ts';
import { el } from '../utils/el.ts';
import { copyText, messageText } from '../utils/message-text.ts';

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

export default (w: Window) => {
  const tagName = 'srf-topic-window';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class TopicWindowImpl extends w.HTMLElement implements TopicWindow {
    page!: TopicPage;
    @query('.title') private heading!: HTMLElement;
    private name = '';
    private detail: TopicDetail | undefined;
    private asking = false;
    private paused = false;  // the last message stands still while it is read
    private drawn = 0;
    private endpoints = el('div', { className: 'topic-modal-endpoints' });
    private echo = el('pre', { className: 'topic-modal-echo' });

    constructor() {
      super();
      this.addEventListener('click', (event) => { if (event.target === this) this.close(); });
      w.document.addEventListener('keydown', (event) => { if (event.key === 'Escape') this.close(); });
      w.setInterval(() => this.ask(), 5000);
      w.setInterval(() => { if (this.name && !this.paused) this.showMessage(); }, 500);
    }

    @onConnectedBodyLight
    render() {
      return `
        <div class="modal-card" role="dialog" aria-modal="true" aria-labelledby="topic-modal-title">
          <div class="modal-head">
            <div id="topic-modal-title" class="title"></div>
            <button class="modal-close" type="button" aria-label="${tr('Close')}">×</button>
          </div>
          <div class="modal-body"></div>
        </div>`;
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

    refresh() {
      if (!this.name) return;
      this.heading.textContent = this.name;
      this.showDetail();
      if (!this.paused) this.showMessage();
      this.draw(this.page.topic(this.name));
    }

    arrived(name: string) {
      if (name !== this.name || performance.now() - this.drawn < 500) return;
      this.drawn = performance.now();
      this.refresh();
    }

    @replaceChildren('.modal-body')
    private draw(topic: Topic | undefined) {
      const name = this.name, stats = this.page.stats(name);
      const row = (key: string, value: string) => el('div', { className: 'topic-modal-row' }, el('span', {}, key), el('span', {}, value));
      const title = el('div', { className: 'topic-modal-name' }, name);
      if (!topic) return [title, row('viz', tr('not registered, not received')), this.endpoints];
      const subscribed = el('input', { type: 'checkbox', checked: Boolean(topic.subscribed), onchange: () => this.subscribe(name, subscribed) });
      const pause = el('input', { type: 'checkbox', checked: this.paused, onchange: () => { this.paused = pause.checked; } });
      const copy = el('button', { type: 'button', className: 'topic-modal-copy', title: tr('Copy the whole last message, also the part cut off here'), onclick: (event) => this.copy(event, name) }, tr('Copy'));
      return [
        title,
        row(tr('kind'), `${this.page.kindName(topic.kind)} (${topic.kind})`),
        row(tr('source'), topic.source || 'core'),
        row('viz qos', topic.qos || 'default'),
        row(tr('subscribed'), topic.subscribed ? tr('on') : tr('off')),
        row(tr('rate'), stats?.hz ? `${stats.hz.toFixed(1)} Hz` : '-'),
        row(tr('received'), String(stats?.count ?? 0)),
        row(tr('queue'), topic.stats || '-'),
        el('label', { className: 'topic-modal-toggle' }, subscribed, ` ${tr('subscribed')}`),
        this.endpoints,
        el('label', { className: 'topic-modal-toggle' }, `${tr('Last message')} · `, pause, ` ${tr('Pause')}`, copy),
        this.echo,
      ];
    }

    private showMessage() { this.echo.textContent = messageText(this.page.message(this.name)); }

    private async subscribe(name: string, box: HTMLInputElement) {
      box.disabled = true;
      try {
        await this.page.subscribe(name, box.checked);
      } catch (error) {
        this.page.toast(`topic ${name}: ${(error as Error).message}`);
      }
      this.refresh();
    }

    private async copy(event: Event, name: string) {
      event.preventDefault();  // inside the label of the pause box
      const ok = await copyText(messageText(this.page.message(name), Infinity));
      this.page.toast(ok ? tr('Message copied: %s', name) : tr('Copying failed'), ok);
    }

    /** who publishes and subscribes: when the window opens and every 5 s while it is open */
    private async ask() {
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

    private showDetail() {
      const line = (className: string, text: string) => el('div', { className }, text);
      if (!this.detail) {
        this.endpoints.replaceChildren(line('endpoint-note', tr('Asking for publishers and subscribers…')));
        return;
      }
      const { type, publishers, subscriptions, unknown } = this.detail;
      this.endpoints.replaceChildren(
        line('endpoint-note', `type ${type || '?'}`),
        ...[{ title: tr('Publishers'), list: publishers }, { title: tr('Subscribers'), list: subscriptions }].flatMap(({ title, list }) => [
          line('endpoint-title', `${title} (${list.length}) ${tr('app · node · class')}`),
          ...list.flatMap((end) => [
            el('div', { className: 'endpoint-who' }, line('', end.app), line('', end.node), line('', end.node_class)),
            line('endpoint-note', end.qos),
            ...(end.stats ? [line(end.attention ? 'endpoint-note attention' : 'endpoint-note', end.stats)] : []),
          ]),
        ]),
        ...unknown.map((app) => line('endpoint-note attention', tr('? no answer from %s: its publishers and subscribers are unknown', app))),
      );
    }
  }

  return tagName;
};
