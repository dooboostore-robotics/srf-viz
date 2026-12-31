// 서비스 부르기: 이름과 값을 보내고 답을 받는다. App 하나에게, 또는 여러 App 에게 한꺼번에
import { Inject, Sim } from '@dooboostore/simple-boot';
import type { ConstructorType } from '@dooboostore/core';
import { RPC_MESSAGE } from '../messages/index.ts';
import { GatewayRepository } from '../repositories/GatewayRepository.ts';
import type { Line } from '../repositories/GatewaySocket.ts';

/** 부르고 답을 기다리는 것. call: 보낸 것 */
interface Pending { call: object; resolve(value: any): void; reject(error: Error): void; timer: number }
/** 글로 온 답 */
interface Reply extends GatewayRepository.Text { ok?: boolean; result?: unknown; error?: string }

export namespace ServiceService {
  export const SYMBOL = Symbol.for('ServiceService');
  export interface Options {
    timeoutMs?: number;
    /** 받을 App "이름#id". '' = 이 viz 자신 (누구에게도 좁히지 않는다). 늘 적는다: 빠뜨린 명령이 모두에게 가지 않게 */
    app: string;
    /** 어느 소켓으로 (기본: service). ActionService 는 action */
    line?: Line;
    /** 이 부르기의 번호, 나가기 전에: 목표의 진행과 결과가 이 번호로 온다 */
    numbered?(id: number): void;
  }
  export interface Answer<Response = unknown> {
    origin: string;
    value?: Response;
    error?: Error;
  }
}

/** 답의 모양 (Response) 은 부르는 쪽이 적는다: call<Paths>('nav/list_plugins'). 안 적으면 unknown. 요청의 모양은 준 값에서 나온다 */
export interface ServiceService {
  call<Response = unknown, Request extends object = object>(name: string, request: Request, options: ServiceService.Options): Promise<Response>;
  /** 여러 App 에게 차례 없이 동시에. 하나가 실패해도 나머지의 답을 준다 */
  callEach<Response = unknown, Request extends object = object>(apps: string[], name: string, request: Request, options?: Omit<ServiceService.Options, 'app'>): Promise<ServiceService.Answer<Response>[]>;
}

export default (container: symbol): ConstructorType<ServiceService> => {
  @Sim({ symbol: ServiceService.SYMBOL, container })
  class ServiceServiceImpl implements ServiceService {
    private readonly pendings = new Map<number, Pending>();
    private sequence = 0;

    constructor(@Inject({ symbol: GatewayRepository.SYMBOL }) private readonly gateway: GatewayRepository) {
      gateway.texts.subscribe(({ id, ok, result, error }: Reply) => { if (id !== undefined) this.settle(id, ok ? result ?? {} : null, error || undefined); });
      gateway.frames.subscribe((frame) => { if (frame.type === RPC_MESSAGE) this.settle(frame.id!, frame.value); });  // 답이 메시지 하나 (메시 전체 …)
      gateway.closed.subscribe(() => { for (const id of [...this.pendings.keys()]) this.settle(id, undefined, 'websocket closed'); });
    }

    call<Response>(name: string, request: object, { timeoutMs = 10000, app, line = 'service', numbered }: ServiceService.Options): Promise<Response> {
      const id = ++this.sequence;
      numbered?.(id);
      const call = { id, method: name, params: request, lang: document.documentElement.lang, app: app || undefined };
      return new Promise((resolve, reject) => {
        const timer = setTimeout(() => this.settle(id, undefined, `${name} timeout`), timeoutMs);
        this.pendings.set(id, { call, resolve, reject, timer });
        if (!this.gateway.send(call, line)) this.settle(id, undefined, 'websocket not connected');
      });
    }

    callEach<Response>(apps: string[], name: string, request: object, options: Omit<ServiceService.Options, 'app'> = {}): Promise<ServiceService.Answer<Response>[]> {
      return Promise.all(apps.map((origin) => this.call<Response>(name, request, { ...options, app: origin })
        .then((value) => ({ origin, value }), (error: Error) => ({ origin, error }))));
    }

    private settle(id: number, value: unknown, error = 'rpc failed') {
      const pending = this.pendings.get(id);
      if (!pending) return;
      this.pendings.delete(id);
      this.gateway.withdraw(pending.call);
      clearTimeout(pending.timer);
      if (value) pending.resolve(value); else pending.reject(new Error(error));
    }
  }
  return ServiceServiceImpl;
};
