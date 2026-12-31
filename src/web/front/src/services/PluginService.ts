// 플러그인: 차례로 불러 자기 host (HostPage 의 것 + PluginHost) 를 주고, 이름으로 찾는다
import { Inject, Sim } from '@dooboostore/simple-boot';
import type { ConstructorType } from '@dooboostore/core';
import { Plugin } from '../models/Plugin.ts';
import { HostPage } from '../plugin/HostPage.ts';
import { PluginHost } from '../plugin/PluginHost.ts';
import { PluginRepository } from '../repositories/PluginRepository.ts';
import { t, type Said } from '../utils/i18n.ts';
import { NoticeService } from './NoticeService.ts';
import { TopicCatalogService } from './TopicCatalogService.ts';
import { TopicService } from './TopicService.ts';

export namespace PluginService {
  export const SYMBOL = Symbol.for('PluginService');
  /** 패널이 놓이는 곳 (components/ControlPanel.ts) */
  export interface Panels {
    add(name: string, title: Said): Plugin.Place;
    /** 다 왔다: 주소가 말한 탭, 없으면 첫 탭을 연다 */
    open(): void;
    /** 자리가 없는 플러그인의 패널은 여기에 */
    readonly body: HTMLElement;
  }
}

export interface PluginService {
  /** 한 번. 하나가 실패해도 나머지는 부른다 */
  start(panels: PluginService.Panels): Promise<void>;
  /** 플러그인마다 다른 것이 빠진 host. start 부터 있다 */
  readonly page: PluginHost.Page;
  /** 모두 불렀다 (실패한 것도 지났다) */
  readonly loaded: Promise<void>;
  /** 아직 안 불렀거나 없으면 null */
  find(name: string): Plugin | null;
  all(): Plugin[];
}

export default (container: symbol): ConstructorType<PluginService> => {
  @Sim({ symbol: PluginService.SYMBOL, container })
  class PluginServiceImpl implements PluginService {
    private readonly plugins = new Map<string, Plugin>();
    private finish!: () => void;
    page!: PluginHost.Page;
    readonly loaded = new Promise<void>((resolve) => { this.finish = resolve; });

    constructor(@Inject({ symbol: PluginRepository.SYMBOL }) private readonly files: PluginRepository, @Inject({ symbol: TopicService.SYMBOL }) private readonly topics: TopicService,
      @Inject({ symbol: TopicCatalogService.SYMBOL }) private readonly catalog: TopicCatalogService, @Inject({ symbol: NoticeService.SYMBOL }) private readonly notices: NoticeService, @Inject({ symbol: HostPage.SYMBOL }) private readonly host: HostPage) {}

    async start(panels: PluginService.Panels) {
      this.page = {
        ...this.host.face(),
        plugin: (name) => this.find(name),
        plugins: () => this.all(),
        requirePlugin: (name, why) => this.require(name, why),
        controlPanel: () => panels.body,
      };
      const entries = await this.files.list().catch((error: Error) => { this.notices.show(`plugins.json: ${error.message}`); return []; });
      for (const entry of entries) await this.add(entry, panels);
      panels.open();
      this.finish();
    }

    find(name: string) { return this.plugins.get(name) ?? null; }
    all() { return [...this.plugins.values()]; }

    private async require(name: string, why = '') {
      await this.loaded;
      const found = this.find(name);
      if (!found) this.notices.show(t('srf-viz.viewer.this_needs_a_plugin_add', why ? `${name} (${why})` : name));
      return found;
    }

    private async add(entry: PluginRepository.Entry, panels: PluginService.Panels) {
      const plugin = new Plugin(entry, panels.add(entry.name, entry.title || entry.name));
      try {
        await plugin.start(await this.files.load(entry), new PluginHost(plugin, this.page, this.topics, this.catalog).face());
        this.plugins.set(plugin.name, plugin);
      } catch (error) {
        console.error(`plugin ${plugin.name}`, error);
        this.notices.show(`plugin ${plugin.name}: ${(error as Error).message}`);
      }
      plugin.leaveEmptyPlace();
    }
  }
  return PluginServiceImpl;
};
