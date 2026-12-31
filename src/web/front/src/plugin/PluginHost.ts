import type { Plugin } from '../models/Plugin.ts';
import type { TopicCatalogService } from '../services/TopicCatalogService.ts';
import type { TopicService } from '../services/TopicService.ts';
import { makeCollapsible } from '../utils/collapsible.ts';
import { say } from '../utils/i18n.ts';

export namespace PluginHost {
  /** 모든 플러그인에게 같은 몫: HostPage + PluginService 가 더하는 것 */
  export type Page = Omit<SrfViz.Host, 'subscribe' | 'registerTopic' | 'addPanel'> & { controlPanel(): HTMLElement };
}

/** 플러그인 하나가 받는 host: 그 플러그인의 이름으로 토픽을 쓰고, 그 플러그인의 탭에 패널을 둔다. 만든 뒤에 불러도 같다 */
export class PluginHost {
  constructor(private readonly plugin: Plugin, private readonly page: PluginHost.Page, private readonly topics: TopicService, private readonly catalog: TopicCatalogService) {}

  /** 공용 host 를 물려받은 객체: 거기서 바뀐 것은 여기서도 바뀐다. 플러그인은 함수를 하나씩 떼어 쓰기도 하니 묶어 준다 */
  face(): SrfViz.Host {
    const own: Omit<SrfViz.Host, keyof PluginHost.Page> = {
      subscribe: (name, callback, options) => this.subscribe(name, callback, options),
      registerTopic: (topic) => this.catalog.register({ ...topic, source: topic.source || this.plugin.source }),
      addPanel: (title, options) => this.addPanel(title, options),
    };
    return Object.assign(Object.create(this.page), own);
  }

  private subscribe(name: string, callback: TopicService.Listener, options: SrfViz.TopicOptions = {}) {
    this.catalog.use(name, this.plugin.source, options).catch((error: Error) => this.page.toast(`topic ${name}: ${error.message}`));
    return this.topics.subscribe(name, callback, options);
  }

  private addPanel(title: SrfViz.Said, { route, routeNote = '', allApps }: SrfViz.PanelOptions = {}) {
    const { document } = this.page.window, section = document.createElement('section'), body = document.createElement('div');
    section.className = 'panel';
    body.className = 'body';
    section.append(say(document.createElement('h2'), title), body);
    (this.plugin.panel ?? this.page.controlPanel()).append(section);
    makeCollapsible(section);
    if (!allApps) {
      const line = document.createElement('srf-viz-panel-route');
      body.append(line);
      line.show(route === 'targets', routeNote);
    }
    return body;
  }
}
