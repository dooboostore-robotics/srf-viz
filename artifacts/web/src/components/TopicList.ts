// <srf-topic-list>: a line for every topic of this viewer: receive it or not, its name, its rate, its kind
import { attribute, createElement, elementDefine, eventChangeDelegateLight, eventClickDelegateLight, onConnectedAfter, onConnectedBody, replaceChildren, subscribeSwcAppMessageBehaviorConnectedDone, swcAppMessage, type SwcAppMessage } from '@dooboostore/simple-web-component';
import { LANG_CHANGED, type Lang } from '../VizAppBody.ts';
import type { Topic } from './TopicWindow.ts';

/** What the list asks of the page (pages/viewer/viewer.js) */
export interface TopicListPage {
  /** the small line under the name */
  meta(topic: Topic): string;
  rate(name: string): string;
  open(name: string): void;
  subscribe(name: string, on: boolean): Promise<unknown>;
  toast(text: string): void;
}

export interface TopicList extends HTMLElement {
  page: TopicListPage;
  show(topics: Iterable<Topic>): void;
  /** these are shown under their App. Returns how many are left here */
  hide(names: Set<string>): number;
  /** a message of this topic came: called for every message, so only the rate is touched */
  arrived(name: string): void;
}

interface Row { line: HTMLElement; box: HTMLInputElement; rate: HTMLElement; meta: HTMLElement }

export default (w: Window) => {
  const tagName = 'srf-topic-list';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class TopicListImpl extends w.HTMLElement implements TopicList {
    page!: TopicListPage;
    private rows = new Map<string, Row>();
    private hiding = new Set<string>();
    private tip = '';

    @onConnectedBody
    render() {
      return '<div class="topics"></div>';
    }

    /** the names changed, or there is a body now */
    @onConnectedAfter
    @replaceChildren('.topics')
    fill() { return [...this.rows.values()].map((row) => row.line); }

    @subscribeSwcAppMessageBehaviorConnectedDone(LANG_CHANGED)
    @attribute((list: HTMLElement) => [...list.querySelectorAll('input')], 'title', { valueKey: 'box' })
    renderLang(@swcAppMessage { data }: SwcAppMessage<Lang>) { return { box: this.tip = data === 'ko' ? '구독 켜기 · 끄기' : 'Subscribe on or off' }; }

    show(topics: Iterable<Topic>) {
      const sorted = [...topics].sort((a, b) => a.name.localeCompare(b.name));
      const names = [...this.rows.keys()].join('\n');
      this.rows = new Map(sorted.map((topic) => [topic.name, this.rows.get(topic.name) ?? this.row(topic.name)]));
      for (const topic of sorted) this.write(this.rows.get(topic.name)!, topic);
      if ([...this.rows.keys()].join('\n') !== names) this.fill();
      this.hide(this.hiding);
    }

    hide(names: Set<string>) {
      this.hiding = names;
      let left = 0;
      for (const [name, { line }] of this.rows) if (!(line.hidden = names.has(name))) ++left;
      return left;
    }

    arrived(name: string) {
      const row = this.rows.get(name);
      if (row) row.rate.textContent = this.page.rate(name);
    }

    private row(name: string): Row {
      const line = createElement(w, 'div', { attrs: { class: 'topic', 'data-topic': name }, innerHtml: '<div class="topic-main"><input type="checkbox"><span class="name"></span><span class="hz"></span><span class="meta"></span></div>' });
      const [box, label, rate, meta] = line.firstElementChild!.children as unknown as [HTMLInputElement, HTMLElement, HTMLElement, HTMLElement];
      box.title = this.tip;
      label.title = label.textContent = name;
      return { line, box, rate, meta };
    }

    private write({ line, box, rate, meta }: Row, topic: Topic) {
      const about = this.page.meta(topic);
      line.classList.toggle('off', !topic.subscribed);
      line.title = `${topic.name}\n${about} · ${topic.qos || 'default'}${topic.stats ? `\n${topic.stats}` : ''}`;
      if (!box.disabled) box.checked = Boolean(topic.subscribed);  // disabled: the person just clicked it and the answer is not here yet
      rate.textContent = this.page.rate(topic.name);
      meta.textContent = about;
      meta.classList.toggle('attention', Boolean(topic.attention));
    }

    private nameOf(event: Event) { return (event.target as HTMLElement).closest<HTMLElement>('.topic')!.dataset.topic!; }

    @eventClickDelegateLight('.topic-main')
    onOpen(event: Event) { if ((event.target as Element).localName !== 'input') this.page.open(this.nameOf(event)); }

    @eventChangeDelegateLight('input')
    async onSubscribe(event: Event) {
      const box = event.target as HTMLInputElement, name = this.nameOf(event), on = box.checked;
      box.disabled = true;
      try {
        await this.page.subscribe(name, on);
      } catch (error) {
        box.checked = !on;
        this.page.toast(`topic ${name}: ${(error as Error).message}`);
      } finally {
        box.disabled = false;
      }
    }
  }

  return tagName;
};
