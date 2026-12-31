// 토픽: 내고, 듣는다. 누가 무엇을 듣는지, 낸 App 마다의 마지막 값을 들고 있다가 값이 오면 듣는 곳에 나눠 준다
import { Inject, Sim } from '@dooboostore/simple-boot';
import type { ConstructorType } from '@dooboostore/core';
import { Listeners } from '../utils/Listeners.ts';
import type { Arriving } from '../utils/MessageParts.ts';
import { Writer } from '../utils/messages.ts';
import { App } from '../models/App.ts';
import { AppService } from './AppService.ts';
import { TargetService } from './TargetService.ts';
import { GatewayRepository } from '../repositories/GatewayRepository.ts';

/** 게이트웨이가 글로 알리는 토픽의 일 */
interface Notice extends GatewayRepository.Text { items?: Arriving[]; topic?: string; origin?: string }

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
  /** 큰 메시지가 어디까지 왔나 (%). robot: 로봇 → 게이트웨이, gateway: 게이트웨이 → 이 화면 */
  export interface Receiving { from: 'robot' | 'gateway'; percent: number }
}

export interface TopicService {
  /** payload = Writer 로 만든 바이트, kind = 종류 번호. 기준 ★ 에게만, name 뒤에 "\0꼬리표" 를 붙이면 그 App 에게만. false = 못 보냈다 */
  publish(name: string, kind: number, payload: Iterable<number>): boolean;
  /** null = 오는 중이 아니다 */
  receiving(name: string, origin?: string): TopicService.Receiving | null;
  /** 온 메시지마다, 그 토픽을 듣는 곳보다 먼저 */
  onMessage(listener: (message: GatewayRepository.Frame) => void): () => void;
  /** 듣지 않는 사이 바뀌었거나 보내다 그만두었다: 들고 있던 값은 옛 것이다 */
  onChanged(listener: (name: string, origin: string) => void): () => void;
  /** receiving() 이 바뀌었다 */
  onReceiving(listener: (name: string) => void): () => void;
  /** 늦게 들어도 App 마다 마지막 값을 하나씩 바로 받는다. 돌려주는 것: 그만 듣기 */
  on<Message = unknown>(name: string, listener: TopicService.Listener<Message>, options?: TopicService.Options): () => void;
  /** 새 값이 왔다 */
  arrived(name: string, origin: string, value: unknown): void;
  /** 기준 ★ 이 바뀌었다: 기준 것만 듣는 곳에 새 기준의 마지막 값을 다시 준다 */
  referenceChanged(): void;
  forget(name: string, origin: string): void;
  forgetApp(origin: string): void;
  clear(): void;
}

export default (container: symbol): ConstructorType<TopicService> => {
  @Sim({ symbol: TopicService.SYMBOL, container })
  class TopicServiceImpl implements TopicService {
    private readonly listeners = new Map<string, Map<TopicService.Listener, boolean>>();  // 토픽 → (듣는 함수 → 모든 App 것을 듣나)
    private readonly last = new Map<string, Map<string, unknown>>();  // 토픽 → (낸 App → 마지막 값)
    private readonly onDemand = new Map<string, number>();  // 고른 동안만 듣는 토픽 (수십 MB 인 latched) → 듣는 부품 수
    private picked: string[] = [];  // 고른 App 들 (이름): 게이트웨이는 고른 App 의 것만 로봇에서 받는다 (여러 화면이 고른 것을 합친다)
    private incoming: Arriving[] = [];  // 로봇 → 게이트웨이에서 오는 중인 것
    private robotWasAway = false;
    private readonly messages = new Listeners<[GatewayRepository.Frame]>();
    private readonly changes = new Listeners<[string, string]>();
    private readonly receivings = new Listeners<[string]>();

    constructor(@Inject({ symbol: GatewayRepository.SYMBOL }) private readonly gateway: GatewayRepository, @Inject({ symbol: AppService.SYMBOL }) private readonly apps: AppService, @Inject({ symbol: TargetService.SYMBOL }) private readonly targets: TargetService) {
      gateway.onOpen(() => { this.tellListening(); this.tellPicked(); });
      gateway.onClose(() => { this.incoming = []; });
      gateway.onFrame((frame) => this.takeFrame(frame));
      gateway.onText((notice) => this.takeNotice(notice));
      gateway.onArriving((name) => this.receivings.tell(name));
      apps.onRobot((connected) => this.robotChanged(connected));
      apps.onReplaced((old) => this.forgetApp(old.origin));
      targets.onChanged(() => { this.picked = [...new Set(targets.origins().map(App.nameOf))]; this.tellPicked(); });
    }

    publish(name: string, kind: number, payload: Iterable<number>) {
      const writer = new Writer(), reference = this.targets.reference();
      writer.u8(2);
      writer.str(reference && !name.includes('\0') ? `${name}\0${reference}` : name);
      writer.u8(kind);
      writer.bytes(payload);
      return this.gateway.send(writer.result());
    }

    receiving(name: string, origin = ''): TopicService.Receiving | null {
      const same = (item: Arriving) => item.topic === name && (!origin || !item.origin || item.origin === origin);
      const percent = (part: number) => Math.min(99, Math.floor(100 * part));
      const arriving = this.gateway.arriving();
      if (arriving && same(arriving)) return { from: 'gateway', percent: percent(arriving.part) };
      const item = this.incoming.find(same);
      return item ? { from: 'robot', percent: percent(item.part) } : null;
    }

    onMessage(listener: (message: GatewayRepository.Frame) => void) { return this.messages.add(listener); }
    onChanged(listener: (name: string, origin: string) => void) { return this.changes.add(listener); }
    onReceiving(listener: (name: string) => void) { return this.receivings.add(listener); }

    on<Message>(name: string, heard: TopicService.Listener<Message>, { allOrigins = false, onDemand = false }: TopicService.Options = {}) {
      const listener = heard as TopicService.Listener;  // 여기부터는 모양이 다른 토픽들이 함께 있다
      let listeners = this.listeners.get(name);
      if (!listeners) this.listeners.set(name, (listeners = new Map()));
      listeners.set(listener, allOrigins || listeners.get(listener) === true);
      for (const [origin, value] of this.last.get(name) ?? []) {
        if (value && (allOrigins || this.targets.fromReference(origin))) this.tell(listener, value, origin);
      }
      if (onDemand) this.listenOnDemand(name, 1);
      return () => { if (listeners.delete(listener) && onDemand) this.listenOnDemand(name, -1); };
    }

    arrived(name: string, origin: string, value: unknown) {
      let byOrigin = this.last.get(name);
      if (!byOrigin) this.last.set(name, (byOrigin = new Map()));
      byOrigin.set(origin, value);
      for (const [listener, allOrigins] of this.listeners.get(name) ?? []) {
        if (allOrigins || this.targets.fromReference(origin)) this.tell(listener, value, origin);
      }
    }

    referenceChanged() {
      for (const [name, byOrigin] of this.last) {
        for (const [origin, value] of byOrigin) {
          if (!origin || !value || !this.targets.fromReference(origin)) continue;
          for (const [listener, allOrigins] of this.listeners.get(name) ?? []) if (!allOrigins) this.tell(listener, value, origin);
        }
      }
    }

    forget(name: string, origin: string) { this.last.get(name)?.delete(origin); }
    forgetApp(origin: string) { for (const byOrigin of this.last.values()) byOrigin.delete(origin); }
    clear() { this.last.clear(); }

    private takeFrame(frame: GatewayRepository.Frame) {
      if (frame.type !== 1) return;
      frame.origin ||= this.apps.self();
      this.messages.tell(frame);
      this.arrived(frame.topic, frame.origin, frame.value);
    }

    private takeNotice({ type, items = [], topic = '', origin = '' }: Notice) {
      if (type === 'incoming') {
        const before = this.incoming;
        this.incoming = items;
        for (const item of [...before, ...items]) this.receivings.tell(item.topic);
      } else if (type === 'changed') {
        this.gateway.dropArriving(topic);
        this.forget(topic, origin);
        this.changes.tell(topic, origin);
      }
    }

    private robotChanged(connected: boolean) {
      if (!connected) {
        const arriving = this.gateway.arriving();
        if (arriving) this.gateway.dropArriving(arriving.topic);
        this.incoming = [];
      } else if (this.robotWasAway) this.tellListening(true);
      this.robotWasAway = !connected;
    }

    private listenOnDemand(name: string, change: 1 | -1) {
      const count = (this.onDemand.get(name) ?? 0) + change;
      if (count > 0) this.onDemand.set(name, count); else this.onDemand.delete(name);
      if (count === (change > 0 ? 1 : 0)) this.tellListening();
    }

    /** 듣는 것의 목록을 알리면 게이트웨이가 마지막 것부터 준다. fresh: 받아 둔 것을 비웠다 — 처음부터 다시 받는다 */
    private tellListening(fresh = false) {
      if (this.gateway.isOpen()) this.gateway.send(JSON.stringify({ type: 'listen', fresh, topics: [...this.onDemand.keys()] }));
    }
    private tellPicked() {
      if (this.gateway.isOpen() && this.picked.length) this.gateway.send(JSON.stringify({ type: 'apps', names: this.picked }));
    }

    /** 하나가 잘못되어도 다른 곳은 받는다 */
    private tell(listener: TopicService.Listener, value: unknown, origin: string) {
      try { listener(value, origin); } catch (error) { console.error(error); }
    }
  }
  return TopicServiceImpl;
};
