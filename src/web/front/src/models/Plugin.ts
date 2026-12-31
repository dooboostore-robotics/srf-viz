import type { PluginRepository } from '../repositories/PluginRepository.ts';
import { t, type Said } from '../utils/i18n.ts';

export namespace Plugin {
  /** 오른쪽 칸에 받은 자리: 탭 하나와 그 패널 */
  export interface Place { tab: HTMLElement; panel: HTMLElement; activate(): void; remove(): void }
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
    const init = module.plugins?.[this.name] ?? module.init;
    if (typeof init === 'function') this.api = (await init(host, this.entry)) ?? null;
    else if (module.plugins) console.error(`plugin ${this.name}: ${this.entry.module} has no plugins.${this.name}`);
  }

  /** 오른쪽에 둔 것이 없으면 (표시 · 뷰만 있는 플러그인) 탭도 없다 */
  leaveEmptyPlace() {
    if (this.place?.panel.childElementCount !== 0) return;
    this.place.remove();
    this.place = null;
  }
}
