// 이 화면에 붙은 App 들. App 사이에 구분이 없다 (로봇 · viz · probe · tui 모두 같다). 무엇을 고르는지는 TargetService
import { Inject, Sim } from '@dooboostore/simple-boot';
import type { ConstructorType } from '@dooboostore/core';
import { App } from '../models/App.ts';
import { AddressRepository } from '../repositories/AddressRepository.ts';
import { GatewayRepository } from '../repositories/GatewayRepository.ts';
import { Listeners } from '../utils/Listeners.ts';
import { ServiceService } from './ServiceService.ts';

export namespace AppService {
  export const SYMBOL = Symbol.for('AppService');
}

export interface AppService {
  /** 한 번, 화면이 켜질 때: 다시 켠 App 의 옛 것을 잊기 시작한다 */
  start(): void;
  /** 이 viz 자신의 App 꼬리표 "이름#id" (아직 모르면 ''). viz 가 낸 것 (출처 없는 메시지) 도 이 App 의 것으로 본다 */
  self(): string;
  /** 꼬리표 차례로 */
  all(): App[];
  get(origin: string): App | undefined;
  /** 처음 보는 꼬리표면 만든다 */
  of(origin: string): App;
  size(): number;
  /** 이름만 받았으면 그 이름의 첫 App 의 꼬리표 */
  resolve(key: string): string;
  /** 이름의 지금 꼬리표 (다시 켠 App 은 살아 있는 새 것). 없으면 '' */
  originOf(name: string): string;
  /** App 을 보이는 꼴 하나: "이름#id" (id 앞 6 자리, 아는 App 과 겹치면 더 길게) */
  label(origin: string): string;
  /** 이 App 에서 끈 표시를 주소에 남긴다 */
  saveDisplays(app: App): void;
  clear(): void;
  onAdded(listener: (app: App) => void): () => void;
  /** 다시 켠 App: 같은 이름의 새 App (id 다름) 이 살아 있어 끊긴 옛 것을 잊었다 */
  onReplaced(listener: (old: App, fresh: App) => void): () => void;
  /** 로봇이 붙었다 · 떨어졌다 */
  onRobot(listener: (connected: boolean) => void): () => void;
}

export default (container: symbol): ConstructorType<AppService> => {
  @Sim({ symbol: AppService.SYMBOL, container })
  class AppServiceImpl implements AppService {
    private tag = '';
    private readonly apps = new Map<string, App>();
    private readonly added = new Listeners<[App]>();
    private readonly replaced = new Listeners<[App, App]>();
    private readonly robot = new Listeners<[boolean]>();

    constructor(@Inject({ symbol: GatewayRepository.SYMBOL }) gateway: GatewayRepository, @Inject({ symbol: ServiceService.SYMBOL }) services: ServiceService, @Inject({ symbol: AddressRepository.SYMBOL }) private readonly address: AddressRepository) {
      gateway.onOpen(() => {
        services.call<{ name?: string; id?: string }>('viz/self', {}, { app: '' }).then(({ name, id }) => { if (name && id) this.tag = `${name}#${id}`; }).catch(() => {});
      });
      gateway.onText((message) => { if (message.type === 'robot') this.robot.tell(Boolean((message as { connected?: boolean }).connected)); });
    }

    start() { setInterval(() => this.forgetRestarted(), 1000); }

    self() { return this.tag; }
    all() { return [...this.apps.values()].sort((a, b) => a.origin.localeCompare(b.origin)); }
    get(origin: string) { return this.apps.get(origin); }
    of(origin: string) {
      let app = this.apps.get(origin);
      if (!app) {
        this.apps.set(origin, (app = new App(origin, this.address.values('off.' + App.nameOf(origin)))));
        this.added.tell(app);
      }
      return app;
    }
    size() { return this.apps.size; }

    resolve(key: string) { return !key || this.apps.has(key) ? key : [...this.apps.values()].find((app) => app.name === key)?.origin ?? key; }
    originOf(name: string) {
      const list = this.all().filter((app) => app.name === name);
      return (list.find((app) => app.live()) ?? list[0])?.origin ?? '';
    }
    label(origin: string) {
      const id = App.idOf(origin);
      if (!id) return origin;
      let digits = 6;
      for (const other of this.apps.values()) while (other.id !== id && digits < 16 && other.id.startsWith(id.slice(0, digits))) digits += 1;
      return `${App.nameOf(origin)}#${id.slice(0, digits)}`;
    }

    saveDisplays(app: App) { this.address.keep({ ['off.' + app.name]: app.off() }); }
    clear() { this.apps.clear(); }

    onAdded(listener: (app: App) => void) { return this.added.add(listener); }
    onReplaced(listener: (old: App, fresh: App) => void) { return this.replaced.add(listener); }
    onRobot(listener: (connected: boolean) => void) { return this.robot.add(listener); }

    private forgetRestarted() {
      for (const app of [...this.apps.values()]) {
        if (app.live()) continue;
        const fresh = [...this.apps.values()].find((other) => other !== app && other.name === app.name && other.live());
        if (!fresh) continue;
        this.apps.delete(app.origin);
        this.replaced.tell(app, fresh);
      }
    }
  }
  return AppServiceImpl;
};
