// 서비스 부르기: 이름과 값을 보내고 답을 받는다. App 하나에게, 또는 여러 App 에게 한꺼번에
import { Sim } from '@dooboostore/simple-boot';
import type { ConstructorType } from '@dooboostore/core';
import { rpc } from '../utils/gateway.ts';
import { state } from '../utils/state.ts';

export namespace ServiceService {
  export const SYMBOL = Symbol.for('ServiceService');
  export type Params = Record<string, unknown>;
  export interface Options {
    timeoutMs?: number;
    /** 받을 App "이름#id". 없으면 기준 ★ */
    app?: string;
  }
  export interface Answer {
    origin: string;
    value?: any;  // 답의 모양은 부르는 쪽이 안다
    error?: Error;
  }
}

export interface ServiceService {
  call(name: string, params?: ServiceService.Params, options?: ServiceService.Options): Promise<any>;
  /** 여러 App 에게 차례 없이 동시에. 하나가 실패해도 나머지의 답을 준다 */
  callEach(apps: string[], name: string, params?: ServiceService.Params, options?: Omit<ServiceService.Options, 'app'>): Promise<ServiceService.Answer[]>;
}

export default (container: symbol): ConstructorType<ServiceService> => {
  @Sim({ symbol: ServiceService.SYMBOL, container })
  class ServiceServiceImpl implements ServiceService {
    call(name: string, params: ServiceService.Params = {}, { timeoutMs = 10000, app }: ServiceService.Options = {}) {
      return rpc(name, params, timeoutMs, app ?? state.focus);
    }

    callEach(apps: string[], name: string, params: ServiceService.Params = {}, options: Omit<ServiceService.Options, 'app'> = {}) {
      return Promise.all(apps.map((origin) => this.call(name, params, { ...options, app: origin || undefined })
        .then((value) => ({ origin, value }), (error: Error) => ({ origin, error }))));
    }
  }
  return ServiceServiceImpl;
};
