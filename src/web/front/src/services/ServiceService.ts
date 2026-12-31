// 서비스 부르기: 이름과 값을 보내고 답을 받는다. App 하나에게, 또는 여러 App 에게 한꺼번에
import { Sim } from '@dooboostore/simple-boot';
import type { ConstructorType } from '@dooboostore/core';
import { rpc } from '../utils/gateway.ts';
import { state } from '../utils/state.ts';

export namespace ServiceService {
  export const SYMBOL = Symbol.for('ServiceService');
  export interface Options {
    timeoutMs?: number;
    /** 받을 App "이름#id". 없으면 기준 ★ */
    app?: string;
  }
  export interface Answer<Response = unknown> {
    origin: string;
    value?: Response;
    error?: Error;
  }
}

/** 답의 모양 (Response) 은 부르는 쪽이 적는다: call<Paths>('nav/list_plugins'). 안 적으면 unknown. 요청의 모양은 준 값에서 나온다 */
export interface ServiceService {
  call<Response = unknown, Request extends object = object>(name: string, request?: Request, options?: ServiceService.Options): Promise<Response>;
  /** 여러 App 에게 차례 없이 동시에. 하나가 실패해도 나머지의 답을 준다 */
  callEach<Response = unknown, Request extends object = object>(apps: string[], name: string, request?: Request, options?: Omit<ServiceService.Options, 'app'>): Promise<ServiceService.Answer<Response>[]>;
}

export default (container: symbol): ConstructorType<ServiceService> => {
  @Sim({ symbol: ServiceService.SYMBOL, container })
  class ServiceServiceImpl implements ServiceService {
    call<Response>(name: string, request: object = {}, { timeoutMs = 10000, app }: ServiceService.Options = {}): Promise<Response> {
      return rpc(name, request, timeoutMs, app ?? state.focus);
    }

    callEach<Response>(apps: string[], name: string, request: object = {}, options: Omit<ServiceService.Options, 'app'> = {}): Promise<ServiceService.Answer<Response>[]> {
      return Promise.all(apps.map((origin) => this.call<Response>(name, request, { ...options, app: origin || undefined })
        .then((value) => ({ origin, value }), (error: Error) => ({ origin, error }))));
    }
  }
  return ServiceServiceImpl;
};
