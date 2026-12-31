// 토픽을 App 마다 나눈다: App 정보가 알려 준 내는 토픽 + 실제로 온 토픽
//   내는 App 이 없는 토픽 (플러그인이 받으려고 걸어 둔 것) 의 주인은 그것을 구독한 이 viz 자신이다
import { Inject, Sim } from '@dooboostore/simple-boot';
import type { ConstructorType } from '@dooboostore/core';
import type { App } from '../models/App.ts';
import { tr } from '../utils/i18n.ts';
import { AppService } from './AppService.ts';
import { ServiceService } from './ServiceService.ts';
import { TargetService } from './TargetService.ts';
import { TopicCatalogService } from './TopicCatalogService.ts';

export namespace AppTopicService {
  export const SYMBOL = Symbol.for('AppTopicService');
  /** info 없음: 게이트웨이에 등록되지 않은 토픽. onlySubscribed: 듣기만 하고 아무도 안 낸다. hz: 이 App 에게서 */
  export interface Topic { name: string; info?: TopicCatalogService.Info; subscribed: boolean; onlySubscribed: boolean; hz?: number }
}

export interface AppTopicService {
  /** 이름 차례로 */
  of(app: App): AppTopicService.Topic[];
  /** 어느 App 아래에든 보이는 토픽들 */
  shown(): Set<string>;
  /** 이 App 에게서 받기를 켜고 끈다 */
  subscribe(app: App, topic: AppTopicService.Topic, on: boolean): Promise<void>;
}

export default (container: symbol): ConstructorType<AppTopicService> => {
  @Sim({ symbol: AppTopicService.SYMBOL, container })
  class AppTopicServiceImpl implements AppTopicService {
    constructor(@Inject({ symbol: AppService.SYMBOL }) private readonly apps: AppService, @Inject({ symbol: TopicCatalogService.SYMBOL }) private readonly catalog: TopicCatalogService,
      @Inject({ symbol: ServiceService.SYMBOL }) private readonly services: ServiceService, @Inject({ symbol: TargetService.SYMBOL }) private readonly targets: TargetService) {}

    of(app: App) {
      const published = this.publishedBy(app), waiting = app.origin === this.apps.self() ? this.waiting() : [];
      return [...new Set([...published, ...waiting])].sort((a, b) => a.localeCompare(b)).map((name): AppTopicService.Topic => {
        const info = this.catalog.get(name);
        return { name, info, subscribed: !!info && info.subscribed !== false && !info.muted?.includes(app.name), onlySubscribed: !published.has(name), hz: app.state.stats.get(name)?.hz };
      });
    }

    shown() {
      const names = this.published();
      if (this.apps.get(this.apps.self())) for (const name of this.waiting()) names.add(name);
      return names;
    }

    async subscribe(app: App, { name, onlySubscribed }: AppTopicService.Topic, on: boolean) {
      const reply = await this.services.call<{ ok?: boolean; error?: string }>(on ? 'topic/subscribe' : 'topic/unsubscribe', onlySubscribed ? { name } : { name, app: app.name }, { app: this.targets.reference() });
      if (!reply.ok) throw new Error(tr(reply.error || 'Subscribing failed'));
      void this.catalog.refresh();
    }

    private publishedBy(app: App) { return new Set([...app.publishes ?? [], ...app.state.stats.keys()]); }
    private published() { return new Set(this.apps.all().flatMap((app) => [...this.publishedBy(app)])); }
    private waiting() {
      const published = this.published();
      return this.catalog.all().map(({ name }) => name).filter((name) => !published.has(name));
    }
  }
  return AppTopicServiceImpl;
};
