// 로봇에게 시키는 것: 주행 · 관절 · 글은 토픽으로, 나머지는 서비스로. 못 보냈으면 화면에 알린다
//   대상 모두에게: 주행 · 정지 · callServiceToTargets (내비 취소 · SLAM 시작/정지 · 지도 load/unload · 충돌 토글)
//   기준 ★ 에게만: 나머지 (목표 · initialpose · 경유점 · 지도 저장/복사 · 장치 패널)
import { Inject, Sim } from '@dooboostore/simple-boot';
import type { ConstructorType } from '@dooboostore/core';
import { jointStateBytes, stringBytes, twistBytes } from '../messages/index.ts';
import { t, tr } from '../utils/i18n.ts';
import { AppService } from './AppService.ts';
import { NoticeService } from './NoticeService.ts';
import { ServiceService } from './ServiceService.ts';
import { TargetService } from './TargetService.ts';
import { TopicService } from './TopicService.ts';

export namespace CommandService {
  export const SYMBOL = Symbol.for('CommandService');
  /** app: 받을 App "이름#id" ('' = 게이트웨이 자신). 없으면 기준 ★ */
  export type Options = Partial<Pick<ServiceService.Options, 'timeoutMs' | 'app'>>;
  export type EachOptions = Pick<ServiceService.Options, 'timeoutMs' | 'line'>;
}

export interface CommandService {
  /** 한 번: 이제부터 대상에서 빠지는 로봇을 세운다 */
  start(): void;
  /** kind = 종류 번호, payload = Writer 로 만든 바이트. 기준 ★ 에게, name 뒤에 "\0꼬리표" 를 붙이면 그 App 에게. App 이 하나도 없으면 모두에게. false = 못 보냈다 */
  publish(name: string, kind: number, payload: Iterable<number>, options?: TopicService.PublishOptions): boolean;
  publishString(name: string, text: string, options?: TopicService.PublishOptions): boolean;
  publishJointState(name: string, names: string[], positions: number[]): boolean;
  /** 대상 모두에게 (App 이 하나도 없으면 — 로봇 한 대 직결 — 모두). to: 꼬리표들을 주면 그들에게. lateral (linear.y) · vertical (linear.z) 은 드론 같은 로봇만 쓴다 */
  publishTwistToTargets(name: string, linear: number, angular: number, lateral?: number, vertical?: number, to?: string[] | null): boolean;
  /** 기준 ★ 에게, options.app 을 주면 그 App 에게. 기준이 아직 없으면 정해질 때까지 기다렸다 보낸다 (TargetService.whenChosen) */
  callService<Response = unknown>(name: string, request?: object, options?: CommandService.Options): Promise<Response>;
  /** 대상 모두에게 차례 없이 동시에. App 이 하나도 없으면 꼬리표 '' 하나 (모두) */
  callServiceToTargets<Response = unknown>(name: string, request?: object, options?: CommandService.EachOptions): Promise<ServiceService.Answer<Response>[]>;
}

export default (container: symbol): ConstructorType<CommandService> => {
  @Sim({ symbol: CommandService.SYMBOL, container })
  class CommandServiceImpl implements CommandService {
    constructor(@Inject({ symbol: TopicService.SYMBOL }) private readonly topics: TopicService, @Inject({ symbol: ServiceService.SYMBOL }) private readonly services: ServiceService,
      @Inject({ symbol: AppService.SYMBOL }) private readonly apps: AppService, @Inject({ symbol: TargetService.SYMBOL }) private readonly targets: TargetService, @Inject({ symbol: NoticeService.SYMBOL }) private readonly notices: NoticeService) {}

    start() { this.targets.drops.subscribe((origins) => this.publishTwistToTargets('cmd_vel_teleop', 0, 0, 0, 0, origins)); }

    publish(name: string, kind: number, payload: Iterable<number>, options?: TopicService.PublishOptions) {
      if (!name.includes('\0') && !this.targets.chosen()) {
        this.notices.show(t('srf-viz.viewer.no_target_yet_try_again'));
        return false;
      }
      if (options?.moves) this.targets.commanded();  // 게임패드처럼 화면을 누르지 않고 모는 것도
      const sent = this.topics.publish(name, kind, payload, options);
      if (!sent) this.notices.show(t('srf-viz.viewer.not_connected_yet_try_again'));
      return sent;
    }
    publishString(name: string, text: string, options?: TopicService.PublishOptions) { return this.publish(name, 2, stringBytes(text), options); }
    publishJointState(name: string, names: string[], positions: number[]) { return this.publish(name, 7, jointStateBytes(names, positions), { moves: true }); }

    publishTwistToTargets(name: string, linear: number, angular: number, lateral = 0, vertical = 0, to: string[] | null = null) {
      const list = to || this.targets.origins();
      if (!list.length && this.apps.size()) return false;  // App 이 붙었는데 대상이 아직 없다 (0.5 초 안): 모두에게 몰지 않는다
      return this.publish(list.length ? [name, ...list].join('\0') : name, 1, twistBytes({ x: linear, y: lateral, z: vertical }, angular), { moves: [linear, angular, lateral, vertical].some((speed) => speed !== 0) });
    }

    callService<Response>(name: string, request?: object, { timeoutMs, app }: CommandService.Options = {}) {
      const send = () => this.services.call<Response>(name, request ?? {}, { timeoutMs, app: app ?? this.targets.reference() });
      return app === undefined ? this.targets.whenChosen(send) : send();
    }

    async callServiceToTargets<Response>(name: string, request?: object, options?: CommandService.EachOptions): Promise<ServiceService.Answer<Response>[]> {
      const list = this.targets.origins();
      if (!list.length && this.apps.size()) return [{ origin: '', error: new Error(tr('srf-viz.viewer.no_target_yet_try_again')) }];
      return this.services.callEach<Response>(list.length ? list : [''], name, request ?? {}, options);
    }
  }
  return CommandServiceImpl;
};
