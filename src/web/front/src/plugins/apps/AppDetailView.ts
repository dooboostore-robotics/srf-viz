// <srf-viz-app-detail>: the connections, topics and services of the App that was pressed. "!": another App has the same one (the same App runs twice)
import { elementDefine } from '@dooboostore/simple-web-component';
import { elementOf } from '../../plugin-parts/util.ts';
import { t } from '../../utils/i18n.ts';
import type { AppDetail, AppId } from './AppInfo.ts';
import { human, ms, serversOf } from './text.ts';

const SHARED = new Set(['rosout', 'diagnostics', 'parameter_events', 'srf/apps']);  // every App has them

export interface AppDetailView extends HTMLElement {
  labelOf(app: AppId): string;
  /** others: the details of the other Apps */
  show(info: AppDetail, others: AppDetail[]): void;
  say(text: SrfViz.Said): void;
}

export default (w: Window) => {
  const tagName = 'srf-viz-app-detail';
  if (w.customElements.get(tagName)) return tagName;
  const element = elementOf(w.document);

  @elementDefine(tagName, { window: w })
  class AppDetailViewImpl extends w.HTMLElement implements AppDetailView {
    labelOf!: (app: AppId) => string;

    say(text: SrfViz.Said) { this.replaceChildren(element('div', 'apps-summary', text)); }

    show(info: AppDetail, others: AppDetail[]) {
      const alsoIn = (kind: 'publishes' | 'services') => (name: string) => others.filter((other) => other[kind]?.includes(name)).map((other) => this.labelOf(other));
      const { links = [], publishes, subscribes, services } = info;
      this.replaceChildren(
        element('div', 'apps-summary', t((tr) => [this.labelOf(info), tr('srf-viz.apps.protocol', info.protocol), info.authenticated ? tr('srf-viz.apps.only_listed_apps') : tr('srf-viz.common.open_to_anyone'), ...(serversOf(info) ? [tr('srf-viz.common.connects_to', serversOf(info))] : [])].join(' · '))),
        element('h3', '', t('srf-viz.apps.connections', links.length)),
        ...links.map((link) => element('div', 'item', t((tr) => `${link.dir === 'out' ? '→' : '←'} ${this.labelOf(link)}  ${link.endpoint}  ${ms(link.rtt_ms)}  ↑${human(link.tx_rate)}/s ↓${human(link.rx_rate)}/s  ${tr('srf-viz.apps.total', human(link.tx_bytes), human(link.rx_bytes))}  ${tr('srf-viz.apps.dropped_2', link.dropped)}`))),
        ...this.section(t('srf-viz.common.publishes'), publishes, (name) => (SHARED.has(name) ? [] : alsoIn('publishes')(name))),
        ...this.section(t('srf-viz.common.subscribes'), subscribes),
        ...this.section(t('srf-viz.common.services'), services, alsoIn('services')));
    }

    private section(title: SrfViz.Said, names: string[] = [], alsoIn: (name: string) => string[] = () => []) {
      return [element('h3', '', t((tr) => `${tr(title)} (${names.length})`)), ...names.map((name) => {
        const who = alsoIn(name);
        return element('div', who.length ? 'item warn' : 'item', who.length ? t('srf-viz.apps.also_2', name, who.join(', ')) : name);
      })];
    }
  }

  return tagName;
};
