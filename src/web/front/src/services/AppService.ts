// 이 화면이 보는 App 들. 지금은 이 viz 자신과 로봇의 연결까지. 붙은 App 의 목록 · 대상 · 기준 ★ 도 여기로 온다 (아직 utils/viewer.js)
import { Inject, Sim } from '@dooboostore/simple-boot';
import type { ConstructorType } from '@dooboostore/core';
import { Listeners } from '../utils/Listeners.ts';
import { GatewayRepository } from '../repositories/GatewayRepository.ts';
import { ServiceService } from './ServiceService.ts';

export namespace AppService {
  export const SYMBOL = Symbol.for('AppService');
}

export interface AppService {
  /** 이 viz 자신의 App 꼬리표 "이름#id" (아직 모르면 ''). viz 가 낸 것 (출처 없는 메시지) 도 이 App 의 것으로 본다 */
  self(): string;
  /** 로봇이 붙었다 · 떨어졌다 */
  onRobot(listener: (connected: boolean) => void): () => void;
}

export default (container: symbol): ConstructorType<AppService> => {
  @Sim({ symbol: AppService.SYMBOL, container })
  class AppServiceImpl implements AppService {
    private tag = '';
    private readonly robot = new Listeners<[boolean]>();

    constructor(@Inject({ symbol: GatewayRepository.SYMBOL }) gateway: GatewayRepository, @Inject({ symbol: ServiceService.SYMBOL }) services: ServiceService) {
      gateway.onOpen(() => {
        services.call<{ name?: string; id?: string }>('viz/self', {}, { app: '' }).then(({ name, id }) => { if (name && id) this.tag = `${name}#${id}`; }).catch(() => {});
      });
      gateway.onText((message) => { if (message.type === 'robot') this.robot.tell(Boolean((message as { connected?: boolean }).connected)); });
    }

    self() { return this.tag; }
    onRobot(listener: (connected: boolean) => void) { return this.robot.add(listener); }
  }
  return AppServiceImpl;
};
