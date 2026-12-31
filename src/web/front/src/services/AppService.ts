// 이 화면에 붙은 App 들. App 사이에 구분이 없다 (로봇 · viz · probe · tui 모두 같다). 무엇을 고르는지는 TargetService
import { Inject, Sim } from '@dooboostore/simple-boot';
import { Subject, type ConstructorType, type Observable } from '@dooboostore/core';
import { App } from '../models/App.ts';
import { AppState } from '../models/AppState.ts';
import { AddressRepository } from '../repositories/AddressRepository.ts';
import { GatewayRepository } from '../repositories/GatewayRepository.ts';
import { ServiceService } from './ServiceService.ts';

const ASK_MS = 5000;

export namespace AppService {
  export const SYMBOL = Symbol.for('AppService');
}

export interface AppService {
  /** 한 번, 화면이 켜질 때: Hz 를 세고, 다시 켠 App 의 옛 것을 잊기 시작한다 */
  start(): void;
  /** 이 viz 자신의 App 꼬리표 "이름#id" (아직 모르면 ''). viz 가 낸 것 (출처 없는 메시지) 도 이 App 의 것으로 본다 */
  self(): string;
  /** 꼬리표 차례로 */
  all(): App[];
  get(origin: string): App | undefined;
  /** 처음 보는 꼬리표면 만든다 */
  of(origin: string): App;
  size(): number;
  /** 모든 App 의 것을 합친 것: 토픽마다 마지막에 온 것 */
  readonly everyone: AppState;
  receive(frame: GatewayRepository.Frame): void;
  /** 들고 있던 값이 옛 것이 되었다 */
  forget(topic: string, origin: string): void;
  /** 이름만 받았으면 그 이름의 첫 App 의 꼬리표 */
  resolve(key: string): string;
  /** 이름의 지금 꼬리표 (다시 켠 App 은 살아 있는 새 것). 없으면 '' */
  originOf(name: string): string;
  /** 이 이름의 App 이 무엇을 받는다고 답한 적이 있나: 지금은 받는 것이 없어도 (다시 켜는 중) 로봇이다 */
  hasReceived(name: string): boolean;
  /** App 을 보이는 꼴 하나: "이름#id" (id 앞 6 자리, 아는 App 과 겹치면 더 길게) */
  label(origin: string): string;
  /** 이 App 을 2D · 3D 에 그리나. 주소에 남는다 */
  setVisible(app: App, on: boolean): void;
  /** 이 App 에서만 표시를 켜고 끈다. 주소에 남는다 */
  setDisplays(app: App, keys: string[], on: boolean): void;
  /** 왕복 시간을 새로 쟀다 (꼬리표마다) */
  measured(links: Map<string, { rtt_ms?: number }>): void;
  readonly added: Observable<App>;
  /** App 정보를 처음 들었다: 내는 토픽을 안다 */
  readonly introduced: Observable<App>;
  /** 이 App 에서 그리는 것을 바꿨다 */
  readonly redrawn: Observable<App>;
  /** 이 App (꼬리표) 이 보냈다 */
  readonly received: Observable<string>;
  /** Hz 를 다시 세었다 */
  readonly counted: Observable<void>;
  /** 게이트웨이나 로봇이 떨어져 App 을 모두 잊었다 */
  readonly cleared: Observable<void>;
  /** 다시 켠 App: 같은 이름의 새 App (id 다름) 이 살아 있어 끊긴 옛 것을 잊었다 */
  readonly replaced: Observable<{ old: App; fresh: App }>;
  /** 로봇이 붙었다 (true) · 떨어졌다 */
  readonly robot: Observable<boolean>;
}

export default (container: symbol): ConstructorType<AppService> => {
  @Sim({ symbol: AppService.SYMBOL, container })
  class AppServiceImpl implements AppService {
    private tag = '';
    private readonly apps = new Map<string, App>();
    private readonly receivers = new Set<string>();  // 이름. App 이 떠나도 남는다
    readonly everyone = new AppState();
    readonly added = new Subject<App>();
    readonly introduced = new Subject<App>();
    readonly redrawn = new Subject<App>();
    readonly received = new Subject<string>();
    readonly counted = new Subject<void>();
    readonly cleared = new Subject<void>();
    readonly replaced = new Subject<{ old: App; fresh: App }>();
    readonly robot = new Subject<boolean>();

    constructor(@Inject({ symbol: GatewayRepository.SYMBOL }) gateway: GatewayRepository, @Inject({ symbol: ServiceService.SYMBOL }) private readonly services: ServiceService, @Inject({ symbol: AddressRepository.SYMBOL }) private readonly address: AddressRepository) {
      gateway.opened.subscribe(() => {
        services.call<{ name?: string; id?: string }>('viz/self', {}, { app: '' }).then(({ name, id }) => { if (name && id) this.tag = `${name}#${id}`; }).catch(() => {});
      });
      gateway.closed.subscribe(() => this.clear());
      gateway.texts.subscribe((message) => {
        if (message.type !== 'robot') return;
        const connected = Boolean((message as { connected?: boolean }).connected);
        if (!connected) this.clear();
        this.robot.next(connected);
      });
    }

    start() {
      setInterval(() => {
        this.everyone.countHz();
        this.counted.next();
      }, 500);
      setInterval(() => {
        for (const app of this.apps.values()) app.state.countHz();
        this.forgetRestarted();
      }, 1000);
      setInterval(() => { for (const app of this.apps.values()) if (app.live() && performance.now() - app.asked >= ASK_MS) void this.ask(app); }, 500);
    }

    self() { return this.tag; }
    all() { return [...this.apps.values()].sort((a, b) => a.origin.localeCompare(b.origin)); }
    get(origin: string) { return this.apps.get(origin); }
    of(origin: string) {
      let app = this.apps.get(origin);
      if (!app) {
        this.apps.set(origin, (app = new App(origin, this.address.values('off.' + App.nameOf(origin)))));
        this.added.next(app);
      }
      return app;
    }
    size() { return this.apps.size; }

    receive({ topic, kind, value, origin }: GatewayRepository.Frame) {
      this.everyone.receive(topic, kind, value);
      if (origin) this.of(origin).receive(topic, kind, value);
      this.received.next(origin);
    }
    forget(topic: string, origin: string) {
      this.everyone.forget(topic);
      this.apps.get(origin)?.state.forget(topic);
    }

    resolve(key: string) { return !key || this.apps.has(key) ? key : [...this.apps.values()].find((app) => app.name === key)?.origin ?? key; }
    originOf(name: string) {
      const list = this.all().filter((app) => app.name === name);
      return (list.find((app) => app.live()) ?? list[0])?.origin ?? '';
    }
    hasReceived(name: string) { return this.receivers.has(name); }
    label(origin: string) {
      const id = App.idOf(origin);
      if (!id) return origin;
      let digits = 6;
      for (const other of this.apps.values()) while (other.id !== id && digits < 16 && other.id.startsWith(id.slice(0, digits))) digits += 1;
      return `${App.nameOf(origin)}#${id.slice(0, digits)}`;
    }

    setVisible(app: App, on: boolean) {
      app.visible = on;
      this.redraw(app);
    }
    setDisplays(app: App, keys: string[], on: boolean) {
      for (const key of keys) app.settings[key] = on;
      this.redraw(app);
    }

    measured(links: Map<string, { rtt_ms?: number }>) { for (const app of this.apps.values()) app.rtt = links.get(app.origin)?.rtt_ms; }

    private redraw(app: App) {
      this.address.keep({ ['off.' + app.name]: app.off() });
      this.redrawn.next(app);
    }

    /** 무엇을 내고 받나: srf/apps 토픽에는 없다. 답이 없으면 다음에 또 묻는다 */
    private async ask(app: App) {
      app.asked = performance.now();
      const info = await this.services.call<{ publishes?: string[]; receives?: number }>('app/info', { app: app.origin }, { timeoutMs: 3000, app: '' }).catch(() => null);
      if (typeof info?.receives === 'number') app.receives = info.receives;
      if (app.receives) this.receivers.add(app.name);
      if (!Array.isArray(info?.publishes)) return;
      const first = !app.publishes;
      app.publishes = new Set(info.publishes);
      if (first) this.introduced.next(app);
    }

    private clear() {
      this.everyone.clear();
      this.apps.clear();
      this.cleared.next();
    }

    private forgetRestarted() {
      for (const app of [...this.apps.values()]) {
        if (app.live()) continue;
        const fresh = [...this.apps.values()].find((other) => other !== app && other.name === app.name && other.live());
        if (!fresh) continue;
        this.apps.delete(app.origin);
        this.replaced.next({ old: app, fresh });
      }
    }
  }
  return AppServiceImpl;
};
