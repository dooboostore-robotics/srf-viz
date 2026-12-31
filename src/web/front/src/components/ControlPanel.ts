// <srf-viz-control-panel>: the right column, a tab for every plugin that puts something there. The open tab is kept in the address
import { Subject } from '@dooboostore/core';
import { Inject } from '@dooboostore/simple-boot';
import { createElement, elementDefine, onConnectedBefore, onConnectedBody, query } from '@dooboostore/simple-web-component';
import type { Plugin } from '../models/Plugin.ts';
import { AddressRepository } from '../repositories/AddressRepository.ts';
import type { PluginService } from '../services/PluginService.ts';
import { say, t, type Said } from '../utils/i18n.ts';

export interface ControlPanel extends HTMLElement, PluginService.Panels {}

export default (w: Window) => {
  const tagName = 'srf-viz-control-panel';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class ControlPanelImpl extends w.HTMLElement implements ControlPanel {
    private address!: AddressRepository;
    private readonly places = new Map<string, Plugin.Place & { visibility: Subject<boolean> }>();
    private shown?: string;
    private opened = false;
    @query('#control-panel-tabs') private tabs!: HTMLElement;
    @query('#control-panel-panels') private panels!: HTMLElement;

    @onConnectedBefore
    take(@Inject({ symbol: AddressRepository.SYMBOL }) address: AddressRepository) { this.address = address; }

    @onConnectedBody
    render() { return '<div id="control-panel-tabs"></div><div id="control-panel-panels"></div>'; }

    add(name: string, title: Said): Plugin.Place {
      const label = t(title), activate = () => this.activate(name);
      // onclick and not a delegate: a plugin's own listener on its tab has to run after ours
      const tab = createElement<HTMLButtonElement>(w, 'button', { attrs: { type: 'button', class: 'plugin-tab', role: 'tab', 'data-tab': name }, property: { onclick: activate } });
      say(say(tab, label), label, 'title');
      const panel = createElement<HTMLElement>(w, 'div', { attrs: { class: 'plugin-view', role: 'tabpanel' } });
      this.tabs.append(tab);
      this.panels.append(panel);
      const place = { tab, panel, visibility: new Subject<boolean>(), activate, remove: () => { tab.remove(); panel.remove(); this.places.delete(name); } };
      this.places.set(name, place);
      return place;
    }

    get body() { return this.panels; }

    open() {
      this.opened = true;
      w.document.body.classList.toggle('no-plugins', !this.places.size);  // no column at all: the views take its room
      w.dispatchEvent(new Event('resize'));
      const asked = this.address.values('tab')[0];
      this.activate(this.places.has(asked) ? asked : this.first());
    }

    private first(): string | undefined { return this.places.keys().next().value; }

    private activate(name?: string) {
      for (const [other, { tab, panel }] of this.places) {
        tab.classList.toggle('active', other === name);
        panel.classList.toggle('active', other === name);
        tab.ariaSelected = String(other === name);
      }
      if (!this.opened) return;
      this.address.keep({ tab: !name || name === this.first() ? [] : [name] });
      if (name === this.shown) return;
      const left = this.shown;
      this.shown = name;
      if (left) this.places.get(left)?.visibility.next(false);
      if (name) this.places.get(name)?.visibility.next(true);
    }
  }

  return tagName;
};
