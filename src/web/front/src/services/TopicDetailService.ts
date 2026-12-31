// 토픽 하나를 자세히: 어느 것을 보자고 했나, 누가 내고 누가 듣나. 보이는 것은 components/TopicWindow.ts
import { Inject, Sim } from '@dooboostore/simple-boot';
import { Subject, type ConstructorType, type Observable } from '@dooboostore/core';
import { ServiceService } from './ServiceService.ts';
import { TargetService } from './TargetService.ts';

export namespace TopicDetailService {
  export const SYMBOL = Symbol.for('TopicDetailService');
  export interface Endpoint { app: string; node: string; node_class: string; qos: string; stats?: string; attention?: boolean }
  /** unknown: 답하지 않은 App 들 */
  export interface Detail { type?: string; publishers: Endpoint[]; subscriptions: Endpoint[]; unknown: string[] }
}

export interface TopicDetailService {
  /** 이 토픽의 창을 연다 */
  open(name: string): void;
  readonly opened: Observable<string>;
  /** 답하지 않는 App 이 있으면 그 시간 제한만큼 걸린다 */
  ask(name: string): Promise<TopicDetailService.Detail>;
}

export default (container: symbol): ConstructorType<TopicDetailService> => {
  @Sim({ symbol: TopicDetailService.SYMBOL, container })
  class TopicDetailServiceImpl implements TopicDetailService {
    readonly opened = new Subject<string>();

    constructor(@Inject({ symbol: ServiceService.SYMBOL }) private readonly services: ServiceService, @Inject({ symbol: TargetService.SYMBOL }) private readonly targets: TargetService) {}

    open(name: string) { this.opened.next(name); }
    ask(name: string) { return this.services.call<TopicDetailService.Detail>('topic/detail', { name }, { timeoutMs: 30000, app: this.targets.reference() }); }
  }
  return TopicDetailServiceImpl;
};
