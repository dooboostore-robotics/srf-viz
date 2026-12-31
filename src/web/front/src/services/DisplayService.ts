// 2D · 3D 의 표시 켜고 끄기. 여기 것은 모든 App 의 값이고, App 마다 끈 것은 App 이 든다. 이 화면의 것은 격자뿐, 나머지 (지도 · TF · 로봇 모델 · scan …) 는 플러그인이 더한다
import { Inject, Sim } from '@dooboostore/simple-boot';
import { Subject, type ConstructorType, type Observable } from '@dooboostore/core';
import { AddressRepository } from '../repositories/AddressRepository.ts';
import type { Said } from '../utils/i18n.ts';
import { DrawingService } from './DrawingService.ts';
import { TopicCatalogService } from './TopicCatalogService.ts';

export namespace DisplayService {
  export const SYMBOL = Symbol.for('DisplayService');
  /** topics: 이 표시가 그리는 토픽 */
  export interface Display { key: string; label: Said; topics?: string[] }
}

export interface DisplayService {
  /** 플러그인이 더한 표시들 */
  all(): DisplayService.Display[];
  has(key: string): boolean;
  /** standard: 처음 값. 주소에 다르게 적혀 있으면 그것을 따른다 */
  add(display: DisplayService.Display, standard: boolean): void;
  /** 모든 App 의 값 */
  isOn(key: string): boolean;
  /** 주소에도 남긴다. 켜면 꺼 둔 그 토픽도 받는다: 안 그러면 켜도 아무것도 안 보인다 */
  set(key: string, on: boolean): void;
  /** 표시 이름 → 켜짐. App 을 그리는 동안에는 그 App 에서 끈 것도 꺼진 것으로 보인다 */
  readonly settings: Readonly<Record<string, boolean>>;
  /** 표시가 늘었거나, 모든 App 의 값을 바꿨다 */
  readonly changes: Observable<void>;
}

export default (container: symbol): ConstructorType<DisplayService> => {
  @Sim({ symbol: DisplayService.SYMBOL, container })
  class DisplayServiceImpl implements DisplayService {
    private readonly displays: DisplayService.Display[] = [];
    private readonly switches = new Map<string, AddressRepository.Switch>();
    readonly settings: Readonly<Record<string, boolean>>;
    readonly changes = new Subject<void>();

    constructor(@Inject({ symbol: AddressRepository.SYMBOL }) private readonly address: AddressRepository, @Inject({ symbol: TopicCatalogService.SYMBOL }) private readonly topics: TopicCatalogService,
      @Inject({ symbol: DrawingService.SYMBOL }) drawing: DrawingService) {
      this.settings = new Proxy({}, {
        has: (_, key: string) => this.has(key),
        get: (_, key: string) => (this.isOn(key) && drawing.app()?.settings[key] === false ? false : this.switches.get(key)?.on),
      });
      this.open('grid', true);
    }

    all() { return [...this.displays]; }
    has(key: string) { return this.switches.has(key); }
    add(display: DisplayService.Display, standard: boolean) {
      this.open(display.key, standard);
      this.displays.push(display);
      this.changes.next();
    }

    isOn(key: string) { return this.switches.get(key)?.on === true; }
    set(key: string, on: boolean) {
      const one = this.switches.get(key);
      if (!one) return;
      one.on = on;
      this.address.keep({ displays: this.address.switched('displays', [...this.switches.values()]) });
      this.changes.next();
      if (on) for (const topic of this.displays.find((display) => display.key === key)?.topics ?? []) this.topics.wake(topic);
    }

    private open(key: string, standard: boolean) { this.switches.set(key, { key, standard, on: this.address.isOn('displays', key, standard) }); }
  }
  return DisplayServiceImpl;
};
