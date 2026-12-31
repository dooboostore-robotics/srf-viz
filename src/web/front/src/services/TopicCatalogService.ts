// 토픽 목록: 게이트웨이가 아는 토픽마다 종류 · qos · 누가 쓰나 · 받고 있나. 여기서 등록하고, 받기를 켜고 끈다
import { Inject, Sim } from '@dooboostore/simple-boot';
import { Subject, type ConstructorType, type Observable } from '@dooboostore/core';
import { AddressRepository } from '../repositories/AddressRepository.ts';
import { GatewayRepository } from '../repositories/GatewayRepository.ts';
import { AppService } from './AppService.ts';
import { ServiceService } from './ServiceService.ts';
import { TargetService } from './TargetService.ts';
import { TopicService } from './TopicService.ts';

const PERIOD = 5000;  // ms

/** topic/register 로 보내는 것 */
interface Registered { name: string; kind: number; qos: string; source: string; subscribe: boolean; on_demand?: boolean }
interface Reply { ok?: boolean; error?: string }

export namespace TopicCatalogService {
  export const SYMBOL = Symbol.for('TopicCatalogService');
  /** 게이트웨이가 아는 그대로. source: 쓰는 플러그인, muted: 이 토픽을 꺼 둔 App 이름들 */
  export interface Info { name: string; kind: number; qos?: string; source?: string; subscribed?: boolean; muted?: string[]; stats?: string; stats_short?: string; attention?: boolean }
  export interface Registration { name: string; kind?: number; qos?: string; source: string; subscribe?: boolean; onDemand?: boolean }
}

export interface TopicCatalogService {
  all(): TopicCatalogService.Info[];
  has(name: string): boolean;
  get(name: string): TopicCatalogService.Info | undefined;
  /** 게이트웨이에 다시 묻는다. 연결이 없으면 조용히 그대로 둔다 */
  refresh(): Promise<void>;
  /** 이제부터 스스로 다시 묻는다 */
  watch(): void;
  register(topic: TopicCatalogService.Registration): Promise<unknown>;
  /** source 가 이 토픽을 듣는다. 목록에 없으면 종류 (kind) 를 준 것은 바로, 안 준 것은 목록에 오를 때 등록한다 */
  use(name: string, source: string, options: { kind?: number; qos?: string }): Promise<void>;
  /** 받기를 켜고 끈다. 끈 것은 주소에 남아 새로고침 · 재연결 뒤에도 꺼 둔다 (플러그인이 다시 구독해도) */
  subscribe(name: string, on: boolean): Promise<unknown>;
  /** 꺼 두었으면 (모두에게, 또는 App 하나에서) 다시 받는다 */
  wake(name: string): void;
  readonly changes: Observable<void>;
}

export default (container: symbol): ConstructorType<TopicCatalogService> => {
  @Sim({ symbol: TopicCatalogService.SYMBOL, container })
  class TopicCatalogServiceImpl implements TopicCatalogService {
    private readonly topics = new Map<string, TopicCatalogService.Info>();
    private readonly registered = new Map<string, Registered>();  // '쓰는 곳:토픽' → 등록한 것. 다시 켜진 게이트웨이는 모르니 재연결 때 다시 등록한다
    private readonly used = new Set<string>();                    // use() 로 등록한 '쓰는 곳:토픽': 한 번만
    private readonly waiting = new Map<string, { name: string; source: string }>();  // 아직 목록에 없는 토픽을 듣는 곳: 플러그인은 목록보다 먼저 올 수 있다
    private openedBefore = false;
    readonly changes = new Subject<void>();

    constructor(@Inject({ symbol: ServiceService.SYMBOL }) private readonly services: ServiceService, @Inject({ symbol: TargetService.SYMBOL }) private readonly targets: TargetService,
      @Inject({ symbol: AddressRepository.SYMBOL }) private readonly address: AddressRepository, @Inject({ symbol: GatewayRepository.SYMBOL }) gateway: GatewayRepository,
      @Inject({ symbol: AppService.SYMBOL }) apps: AppService, @Inject({ symbol: TopicService.SYMBOL }) messages: TopicService) {
      gateway.opened.subscribe(() => {
        if (this.openedBefore) for (const one of this.registered.values()) this.call('topic/register', one).catch(() => {});
        this.openedBefore = true;
        setTimeout(() => this.refresh(), 0);
      });
      messages.messages.subscribe(({ topic, kind }) => this.heard(topic, kind));
      messages.receivings.subscribe((topic) => this.heard(topic, 0));
      apps.counted.subscribe(() => { for (const [topic, { kind }] of apps.everyone.stats) this.heard(topic, kind); });  // 게이트웨이의 목록에는 없는 것
    }

    all() { return [...this.topics.values()]; }
    has(name: string) { return this.topics.has(name); }
    get(name: string) { return this.topics.get(name); }

    async refresh() {
      const reply = await this.call<{ topics?: TopicCatalogService.Info[] }>('topic/list', {}).catch(() => null);
      if (reply) this.show(Array.isArray(reply.topics) ? reply.topics : []);
    }

    watch() {
      void this.refresh();
      setInterval(() => this.refresh(), PERIOD);
    }

    async register({ name, kind, qos = 'default', source, subscribe = true, onDemand = false }: TopicCatalogService.Registration) {
      if (!name) throw new Error('a topic name is needed');
      if (!Number.isInteger(kind)) throw new Error('a topic kind is needed');
      return this.send({ name, kind: kind!, qos, source, subscribe, on_demand: onDemand });
    }

    async use(name: string, source: string, { kind, qos }: { kind?: number; qos?: string }) {
      const key = `${source}:${name}`, known = this.topics.get(name);
      if (this.used.has(key)) return;
      if (!known && !Number.isInteger(kind)) { this.waiting.set(key, { name, source }); return; }
      this.used.add(key);
      // 아는 토픽은 이름만 올린다. qos 도 아는 그대로: 안 적으면 꺼 둔 토픽의 qos 가 기본으로 바뀐다
      if (known) await this.send({ name, kind: known.kind, qos: known.qos ?? 'default', source, subscribe: false }).catch(() => {});
      else await this.send({ name, kind: kind!, qos: qos || 'sensor', source, subscribe: true });
    }

    async subscribe(name: string, on: boolean) {
      const off = this.off();
      if (on) off.delete(name); else off.add(name);  // 먼저 적는다: 켰는데 "꺼 둔 토픽" 이라는 기억이 다시 끄지 않게
      this.address.keep({ topicsoff: [...off] });
      const reply = await this.call(on ? 'topic/subscribe' : 'topic/unsubscribe', { name });
      if (!reply.ok) throw new Error(reply.error || 'topic subscription failed');
      await this.refresh();
      return reply;
    }

    wake(name: string) {
      const info = this.topics.get(name);
      if (info?.subscribed === false) this.subscribe(name, true).catch(() => {});
      for (const app of info?.muted ?? []) this.call('topic/subscribe', { name, app }).then(() => this.refresh()).catch(() => {});
    }

    /** 이 토픽의 것이 왔다: 목록에 없던 것이면 더한다 */
    private heard(name: string, kind: number) {
      if (this.topics.has(name)) return;
      this.topics.set(name, { name, kind, source: 'live', subscribed: true, qos: 'default' });
      this.changes.next();
    }

    private async send(topic: Registered) {
      this.registered.set(`${topic.source}:${topic.name}`, topic);
      const reply = await this.call('topic/register', topic);
      if (!reply.ok) throw new Error(reply.error || 'topic register failed');
      await this.refresh();
      return reply;
    }

    private show(topics: TopicCatalogService.Info[]) {
      const off = this.off();
      this.topics.clear();
      for (const info of topics) {
        if (info.subscribed && off.has(info.name)) {
          info.subscribed = false;  // 화면은 바로 꺼진 것으로, 게이트웨이에도 끈다
          this.call('topic/unsubscribe', { name: info.name }).catch(() => {});
        }
        this.topics.set(info.name, info);
      }
      this.changes.next();
      for (const [key, { name, source }] of [...this.waiting]) if (this.topics.has(name) && this.waiting.delete(key)) void this.use(name, source, {});
    }

    private off() { return new Set(this.address.values('topicsoff')); }
    private call<Response = Reply>(name: string, request: object) { return this.services.call<Response>(name, request, { app: this.targets.reference() }); }
  }
  return TopicCatalogServiceImpl;
};
