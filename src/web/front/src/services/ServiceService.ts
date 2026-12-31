// 서비스 부르기: 이름과 값을 보내고 답을 받는다. App 하나에게, 또는 여러 App 에게 한꺼번에
import { Inject, Sim } from '@dooboostore/simple-boot';
import type { ConstructorType } from '@dooboostore/core';
import { RPC_MESSAGE } from '../utils/messages.ts';
import { state } from '../utils/state.ts';
import { GatewayRepository } from '../repositories/GatewayRepository.ts';

/** 부르고 답을 기다리는 것. data: 보낸 글 */
interface Pending { data: string; resolve(value: any): void; reject(error: Error): void; timer: number }
/** 글로 온 답 */
interface Reply extends GatewayRepository.Text { ok?: boolean; result?: unknown; error?: string }

export namespace ServiceService {
  export const SYMBOL = Symbol.for('ServiceService');
  export interface Options {
    timeoutMs?: number;
    /** 받을 App "이름#id". 없으면 기준 ★, '' = 이 viz 자신 (누구에게도 좁히지 않는다) */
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
    private readonly pendings = new Map<number, Pending>();
    private sequence = 0;

    constructor(@Inject({ symbol: GatewayRepository.SYMBOL }) private readonly gateway: GatewayRepository) {
      gateway.onText(({ id, ok, result, error }: Reply) => { if (id !== undefined) this.settle(id, ok ? result ?? {} : null, error || undefined); });
      gateway.onFrame((frame) => { if (frame.type === RPC_MESSAGE) this.settle(frame.id!, frame.value); });  // 답이 메시지 하나 (메시 전체 …)
      gateway.onClose(() => { for (const id of [...this.pendings.keys()]) this.settle(id, undefined, 'websocket closed'); });
    }

    call<Response>(name: string, request: object = {}, { timeoutMs = 10000, app }: ServiceService.Options = {}): Promise<Response> {
      const id = ++this.sequence;
      const data = JSON.stringify({ id, method: name, params: request, lang: document.documentElement.lang, app: (app ?? state.focus) || undefined });
      return new Promise((resolve, reject) => {
        const timer = setTimeout(() => this.settle(id, undefined, `${name} timeout`), timeoutMs);
        this.pendings.set(id, { data, resolve, reject, timer });
        if (!this.gateway.send(data)) this.settle(id, undefined, 'websocket not connected');
      });
    }

    callEach<Response>(apps: string[], name: string, request: object = {}, options: Omit<ServiceService.Options, 'app'> = {}): Promise<ServiceService.Answer<Response>[]> {
      return Promise.all(apps.map((origin) => this.call<Response>(name, request, { ...options, app: origin || undefined })
        .then((value) => ({ origin, value }), (error: Error) => ({ origin, error }))));
    }

    private settle(id: number, value: unknown, error = 'rpc failed') {
      const pending = this.pendings.get(id);
      if (!pending) return;
      this.pendings.delete(id);
      this.gateway.withdraw(pending.data);
      clearTimeout(pending.timer);
      if (value) pending.resolve(value); else pending.reject(new Error(error));
    }
  }
  return ServiceServiceImpl;
};
