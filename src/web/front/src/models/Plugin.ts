import type { Observable } from '@dooboostore/core';
import type { PluginRepository } from '../repositories/PluginRepository.ts';
import { t, type Said } from '../utils/i18n.ts';
import { PluginScreen } from './PluginScreen.ts';

export namespace Plugin {
  /** 오른쪽 칸에 받은 자리: 탭 하나와 그 패널 */
  export interface Place { tab: HTMLElement; panel: HTMLElement; visibility: Observable<boolean>; activate(): void; remove(): void }
}

/** 불러온 플러그인 하나 */
export class Plugin implements SrfViz.Plugin {
  readonly name: string;
  readonly title: Said;
  /** 등록하는 토픽에 적는 이름 */
  readonly source: string;
  module: unknown = null;
  api: unknown = null;

  constructor(private readonly entry: PluginRepository.Entry, private place: Plugin.Place | null) {
    this.name = entry.name;
    this.source = entry.title || entry.name;
    this.title = t(this.source);
  }

  get panel() { return this.place?.panel ?? null; }
  get tab() { return this.place?.tab ?? null; }
  activate() { this.place?.activate(); }

  async start(module: PluginRepository.Module, host: SrfViz.Host) {
    this.module = module;
    const make = module.default?.[this.name], init = module.plugins?.[this.name] ?? module.init;
    if (make) this.settle(await make(host, this.entry), host);
    else if (init) this.api = (await init(host, this.entry)) ?? null;
    else throw new Error(`${this.entry.module} has no default.${this.name}`);
  }

  private settle(definition: SrfViz.PluginDefinition, host: SrfViz.Host) {
    const { main, menu = [], overlays = [], api = null } = definition;
    this.api = api;
    if (main) {
      const { factory, connected, disconnected, ...options } = main, view = host.addView({ id: this.name, ...options });
      this.follow(view.visibility, new PluginScreen(host, main, view.panel));
    }
    for (const one of [menu].flat()) this.follow(this.place!.visibility, new PluginScreen(host, one, host.addPanel(one.title, one)));
    for (const overlay of overlays) host.addOverlay(overlay);
    definition.placed?.();
  }

  private follow(visibility: Observable<boolean>, screen: PluginScreen) { visibility.subscribe((on) => screen.show(on)); }

  /** 오른쪽에 둔 것이 없으면 (표시 · 뷰만 있는 플러그인) 탭도 없다 */
  leaveEmptyPlace() {
    if (this.place?.panel.childElementCount !== 0) return;
    this.place.remove();
    this.place = null;
  }
}
