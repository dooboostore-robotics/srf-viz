// <srf-viz-topic-picker>: one line of a panel to choose a topic (the Topic field of an RViz display, Qt: qt/topic_picker.hpp, the same rules). In a plugin:
//   const imu = document.createElement('srf-viz-topic-picker');
//   imu.start(host, { label: 'imu', type: 'sensor_msgs/Imu', kind: 5, topic: 'imu/data', key: 'iphone.imu', qos: 'sensor',
//     onMessage(message, origin) { … },   // only of the chosen topic: another one is chosen, the element subscribes again
//     onChange(topic) { … } });           // another topic was chosen (to clear the old values)
//   panel.append(imu);
// The list: topics of the same type that the reference App ★ publishes (without one: all Apps), any other name can be typed. The choice stays in the address
// (topic.<key>) and wins over the default. It says so when nobody publishes the topic now.
import { attribute, createElement, elementDefine, eventChangeDelegateLight, innerText, onConnectedAfter, onConnectedBody, property, query, replaceChildren, subscribeSwcAppMessageBehaviorConnectedDone } from '@dooboostore/simple-web-component';
import { LANG_CHANGED } from '../VizAppBody.ts';
import { say, t, tr, type Said } from '../utils/i18n.ts';

/** what an App says about itself */
interface AppInfo { endpoints?: { publisher?: boolean; type: string; topic: string }[] }
type TopicPickerHost = { callService(name: 'app/info', request: { app: string }): Promise<AppInfo | null> } & SrfViz.Host;

export interface TopicPickerOptions {
  label: Said;
  type: string;
  kind: number;
  /** the default */
  topic: string;
  /** the name of the choice in the address */
  key: string;
  /** 'latched' with listening: false: only this page switches. The gateway subscribes when the first page does, keeps the last message and gives it once to every page that listens */
  qos?: string;
  /** the shape of a message depends on the topic */
  onMessage?(message: any, origin: string): void;
  onChange?(topic: string): void;
  allOrigins?: boolean;
  /** false: not subscribed until listen(true), for topics that are large or costly to make */
  listening?: boolean;
  /** keep `available` up to date also while the line is not seen */
  watch?: boolean;
}

export interface TopicPicker extends HTMLElement {
  readonly topic: string;
  /** does anybody publish it now? null: not known yet */
  readonly available: boolean | null;
  start(host: TopicPickerHost, options: TopicPickerOptions): void;
  /** '' = back to the default */
  choose(name: string): void;
  listen(on: boolean): void;
  /** the gateway has subscribed to the chosen topic */
  ready(): Promise<void>;
}

/** the same as core/models/topics/topic_choice.cpp */
const topicsOfType = (info: AppInfo | null, type: string) => (info?.endpoints ?? []).filter((end) => end.publisher && end.type === type).map((end) => end.topic);
const kept = (host: TopicPickerHost, key: string) => { const name = host.router.getSearchParams().get('topic.' + key) ?? ''; return /^[\w~\/.-]{1,200}$/.test(name) ? name : ''; };

export default (w: Window) => {
  const tagName = 'srf-viz-topic-picker';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class TopicPickerImpl extends w.HTMLElement implements TopicPicker {
    topic = '';
    available: boolean | null = null;
    private viz!: TopicPickerHost;  // not `host`: SWC climbs from a node to its parent by `.host` when the element is not in the page yet
    private options!: TopicPickerOptions;
    private listening = true;
    private found: string[] = [];
    private stop?: () => void;
    private added = '';  // what this element switched on at the gateway
    private turn: Promise<void> = Promise.resolve();  // on and off at the gateway one after the other: off never overtakes on
    @query('select') private list!: HTMLSelectElement | null;

    @onConnectedBody
    render() {
      return `
        <style>srf-viz-topic-picker > .side { display: grid; gap: 2px; min-width: 0; } srf-viz-topic-picker select { min-width: 0; }</style>
        <label></label>
        <div class="side"><select></select><div class="value warn" hidden>${t('srf-viz.topic_picker.not_there_now')}</div></div>
      `;
    }

    start(host: TopicPickerHost, options: TopicPickerOptions) {
      this.classList.add('field');
      this.viz = host;
      this.options = options;
      this.topic = kept(host, options.key) || options.topic;
      this.listening = options.listening ?? true;
      this.follow();
      // also before it is in the page: its panel may not have been opened yet
      host.references.subscribe(() => this.onReference());
      w.setInterval(() => { if (options.watch || this.offsetParent !== null) this.refresh(); }, 5000);
      this.refresh();
    }

    ready() { return this.turn; }

    listen(on: boolean) {
      this.listening = on;
      this.follow();
    }

    choose(next: string) {
      const { key, topic: standard, onChange } = this.options, name = next || standard;
      this.viz.router.replaceUpsertSearchParam({ ['topic.' + key]: name === standard ? [] : [name] });  // the default is not kept: it follows the App when that changes its default
      const moved = name !== this.topic;
      this.topic = name;
      if (moved && this.available !== null) this.available = this.found.includes(name);
      this.show();
      if (!moved) return;
      onChange?.(name);
      this.follow();
    }

    @subscribeSwcAppMessageBehaviorConnectedDone(LANG_CHANGED)
    onLang() { this.show(); }

    @onConnectedAfter
    private show() {
      this.showNames();
      this.showMissing();
    }

    @innerText('label', { valueKey: 'label' })
    @attribute('select', 'aria-label', { valueKey: 'about' })
    @attribute('select', 'title', { valueKey: 'title' })
    @replaceChildren('select', { valueKey: 'names' })
    private showNames() {
      if (!this.options) return undefined;
      const { label, type, topic: standard } = this.options;
      const option = (value: string, textContent: string) => createElement(w, 'option', { property: { value, textContent, selected: value === this.topic } });
      const names = [...new Set([...this.found, standard, this.topic])].sort();  // the default and the chosen one also when they are not there now
      return {
        label: tr(label), about: tr('srf-viz.topic_picker.topic_2', label), title: tr('srf-viz.topic_picker.topics_with_the_type_from_2', type),
        names: [...names.map((name) => option(name, name === standard ? `${name} ${tr('srf-viz.topic_picker.default_2')}` : name)), option('', tr('srf-viz.topic_picker.type_a_name'))],
      };
    }

    @property('.warn', 'hidden')
    private showMissing() { return this.available !== false; }

    private follow() {
      const { viz: host, options: { label, kind, key, qos = 'default', onMessage, allOrigins = false } } = this;
      this.stop?.();
      this.stop = undefined;
      if (!onMessage) return;
      const onDemand = this.options.listening === false && qos === 'latched';
      const name = this.listening ? this.topic : '';
      if (name) this.stop = host.subscribe(name, onMessage as Parameters<SrfViz.Host['subscribe']>[1], { allOrigins, onDemand });
      if (onDemand && !name) return;
      this.turn = this.turn.then(async () => {
        if (onDemand) return void await host.registerTopic({ name, kind, qos, source: key, onDemand });
        if (this.added && this.added !== name) {  // only what this element switched on, others may receive the rest. Registered as off, so that it does not come back after a new connection
          await host.registerTopic({ name: this.added, kind, qos, source: key, subscribe: false });
          await host.callService('topic/unsubscribe', { name: this.added });
          this.added = '';
        }
        if (!name) return;
        if (!host.topicInfo(name)?.subscribed) this.added = name;
        await host.registerTopic({ name, kind, qos, source: key });  // no change when it is received already
      }).catch((error) => host.toast(t((tr) => `${tr(label)}: ${error.message}`)));
    }

    @eventChangeDelegateLight('select')
    onPick() {
      const list = this.list!, picked = list.value, { label, type } = this.options;
      list.value = this.topic;
      const name = picked || w.prompt(tr('srf-viz.topic_picker.topic_name_2', label, type), this.topic)?.trim();
      if (name) this.choose(name);
    }

    private onReference() {
      this.found = [];
      this.available = null;
      this.show();
      this.refresh();
    }

    private async refresh() {
      if (!this.options) return;
      const { viz: host, options: { type } } = this;
      const reference = host.reference(), apps = reference ? [reference] : host.apps().map((app) => app.origin);
      const answers = (await Promise.all(apps.map((app) => host.callService('app/info', { app }).catch(() => null)))).filter((info) => Array.isArray(info?.endpoints));
      if (!answers.length || reference !== host.reference()) return;
      this.found = answers.flatMap((info) => topicsOfType(info, type));
      this.available = this.found.includes(this.topic) || (answers.length < apps.length ? null : false);  // an App did not answer: do not say that it is not there
      this.showMissing();
      if (w.document.activeElement !== this.list) this.showNames();  // the list stays while somebody chooses
    }
  }

  return tagName;
};
