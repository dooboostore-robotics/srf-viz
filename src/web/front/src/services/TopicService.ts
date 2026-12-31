// 토픽 듣기: 누가 무엇을 듣는지, 낸 App 마다의 마지막 값. 값이 오면 듣는 곳에 나눠 준다
import { Sim } from '@dooboostore/simple-boot';
import type { ConstructorType } from '@dooboostore/core';
import { listenOnDemand } from '../utils/gateway.ts';
import { isFocused } from '../utils/state.ts';

export namespace TopicService {
  export const SYMBOL = Symbol.for('TopicService');
  /** origin: 낸 App "이름#id", 이 App 안에서 낸 것은 '' */
  export type Listener<Message = unknown> = (value: Message, origin: string) => void;
  export interface Options {
    /** 기준 ★ 과 상관없이 모든 App 것을 듣는다 (Teleop · Diagnostics · Apps) */
    allOrigins?: boolean;
    /** 듣는 곳이 있을 때만 서버가 보내는 토픽 */
    onDemand?: boolean;
  }
}

export interface TopicService {
  /** 늦게 들어도 App 마다 마지막 값을 하나씩 바로 받는다. 돌려주는 것: 그만 듣기 */
  on<Message = unknown>(name: string, listener: TopicService.Listener<Message>, options?: TopicService.Options): () => void;
  /** 새 값이 왔다 */
  arrived(name: string, origin: string, value: unknown): void;
  /** 기준 ★ 이 바뀌었다: 기준 것만 듣는 곳에 새 기준의 마지막 값을 다시 준다 */
  focusChanged(): void;
  forget(name: string, origin: string): void;
  forgetApp(origin: string): void;
  clear(): void;
}

export default (container: symbol): ConstructorType<TopicService> => {
  @Sim({ symbol: TopicService.SYMBOL, container })
  class TopicServiceImpl implements TopicService {
    private readonly listeners = new Map<string, Map<TopicService.Listener, boolean>>();  // 토픽 → (듣는 함수 → 모든 App 것을 듣나)
    private readonly last = new Map<string, Map<string, unknown>>();  // 토픽 → (낸 App → 마지막 값)

    on<Message>(name: string, heard: TopicService.Listener<Message>, { allOrigins = false, onDemand = false }: TopicService.Options = {}) {
      const listener = heard as TopicService.Listener;  // 여기부터는 모양이 다른 토픽들이 함께 있다
      let listeners = this.listeners.get(name);
      if (!listeners) this.listeners.set(name, (listeners = new Map()));
      listeners.set(listener, allOrigins || listeners.get(listener) === true);
      for (const [origin, value] of this.last.get(name) ?? []) {
        if (value && (allOrigins || isFocused(origin))) this.tell(listener, value, origin);
      }
      if (onDemand) listenOnDemand(name, 1);
      return () => { if (listeners.delete(listener) && onDemand) listenOnDemand(name, -1); };
    }

    arrived(name: string, origin: string, value: unknown) {
      let byOrigin = this.last.get(name);
      if (!byOrigin) this.last.set(name, (byOrigin = new Map()));
      byOrigin.set(origin, value);
      for (const [listener, allOrigins] of this.listeners.get(name) ?? []) {
        if (allOrigins || isFocused(origin)) this.tell(listener, value, origin);
      }
    }

    focusChanged() {
      for (const [name, byOrigin] of this.last) {
        for (const [origin, value] of byOrigin) {
          if (!origin || !value || !isFocused(origin)) continue;
          for (const [listener, allOrigins] of this.listeners.get(name) ?? []) if (!allOrigins) this.tell(listener, value, origin);
        }
      }
    }

    forget(name: string, origin: string) { this.last.get(name)?.delete(origin); }
    forgetApp(origin: string) { for (const byOrigin of this.last.values()) byOrigin.delete(origin); }
    clear() { this.last.clear(); }

    /** 하나가 잘못되어도 다른 곳은 받는다 */
    private tell(listener: TopicService.Listener, value: unknown, origin: string) {
      try { listener(value, origin); } catch (error) { console.error(error); }
    }
  }
  return TopicServiceImpl;
};
