// 대상 (명령을 같이 받는 App 들) 과 기준 ★ (화면 · 따라가기 · 한 App 에게만 가는 명령). core::Robots 와 같은 규칙
//   App 이 있으면 대상은 하나 이상, 기준은 대상 안. 이름으로 고른다: 다시 켠 App (id 다름) 도 그대로 대상이다
//   사람이 고른 것만 주소에 적는다 (targets=기준&targets=나머지…). 저절로 고른 것은 적지 않는다
import { Inject, Sim } from '@dooboostore/simple-boot';
import type { ConstructorType } from '@dooboostore/core';
import { App } from '../models/App.ts';
import { AddressRepository } from '../repositories/AddressRepository.ts';
import { Listeners } from '../utils/Listeners.ts';
import { AppService } from './AppService.ts';

export namespace TargetService {
  export const SYMBOL = Symbol.for('TargetService');
}

export interface TargetService {
  /** 한 번, 화면이 켜지고 주소가 열린 뒤: 주소의 대상을 읽고 고르기 시작한다 */
  start(): void;
  /** 기준 ★ 의 꼬리표. '' = 아직 없다 */
  reference(): string;
  /** 기준 ★ 이 없거나, 이 App 안에서 냈거나, 기준 ★ 이 낸 것 */
  fromReference(origin: string): boolean;
  /** 대상들의 꼬리표 */
  origins(): string[];
  /** 대상이 아니면 대상에도 넣는다. 이름만 주면 그 이름의 첫 App */
  setReference(key?: string): void;
  /** 대상에 넣고 뺀다. false = 하나 남은 대상이라 못 뺀다 */
  set(origin: string, on: boolean): boolean;
  /** 이 App 만 대상 + 기준 ★ */
  only(origin: string): void;
  all(): void;
  /** 기준 ★ 만 남긴다 */
  none(): void;
  onReference(listener: (origin: string) => void): () => void;
  /** 대상이나 기준이 바뀌었다 */
  onChanged(listener: () => void): () => void;
  /** 사람이 대상에서 뺐다: 움직이고 있으면 세워야 한다 */
  onDropped(listener: (origins: string[]) => void): () => void;
}

export default (container: symbol): ConstructorType<TargetService> => {
  @Sim({ symbol: TargetService.SYMBOL, container })
  class TargetServiceImpl implements TargetService {
    private readonly names = new Set<string>();
    private star = '';
    private saved: string[] = [];                  // 주소에 적혀 있던 대상
    private savedReference = '';                   // 그 가운데 기준. 사람이 고르면 비운다: 나중에 붙어도 바꾸지 않는다
    private readonly applied = new Set<string>();  // 적혀 있던 것을 이미 적용한 이름 (붙을 때 한 번)
    private choosing = false;                      // 저절로 고르는 중
    private told = '';
    private readonly references = new Listeners<[string]>();
    private readonly changes = new Listeners<[]>();
    private readonly drops = new Listeners<[string[]]>();

    constructor(@Inject({ symbol: AppService.SYMBOL }) private readonly apps: AppService, @Inject({ symbol: AddressRepository.SYMBOL }) private readonly address: AddressRepository) {
      apps.onReplaced((old, fresh) => { if (this.star === old.origin) this.byItself(() => this.setReference(fresh.origin)); });
    }

    start() {
      this.saved = this.address.values('targets');
      this.savedReference = this.saved[0] ?? '';
      setInterval(() => this.byItself(() => this.choose()), 500);
    }

    reference() { return this.star; }
    fromReference(origin: string) { return !this.star || !origin || origin === this.star; }
    origins() { return [...new Set([...this.names].map((name) => this.apps.originOf(name)).filter(Boolean))].sort(); }

    setReference(key = '') {
      if (!this.choosing) this.savedReference = '';
      const origin = this.apps.resolve(key);
      if (origin === this.star) return;
      this.star = origin;
      if (origin) this.names.add(this.apps.of(origin).name);
      this.references.tell(origin);
      this.changed();
    }

    set(origin: string, on: boolean) {
      const name = App.nameOf(origin);
      if (on) this.names.add(name);
      else {
        if (!this.names.has(name)) return true;
        if (this.origins().length <= 1) return false;
        this.names.delete(name);
        this.drops.tell([origin]);
        if (App.nameOf(this.star) === name) this.setReference(this.origins()[0]);
      }
      this.changed();
      return true;
    }

    only(origin: string) {
      this.setReference(origin);
      this.keepOnly(origin);
    }
    all() {
      for (const app of this.apps.all()) if (!app.silent) this.names.add(app.name);
      this.changed();
    }
    none() { this.keepOnly(this.star); }

    onReference(listener: (origin: string) => void) { return this.references.add(listener); }
    onChanged(listener: () => void) { return this.changes.add(listener); }
    onDropped(listener: (origins: string[]) => void) { return this.drops.add(listener); }

    private keepOnly(origin: string) {
      const dropped = this.origins().filter((other) => other !== origin);
      this.names.clear();
      if (origin) this.names.add(App.nameOf(origin));
      if (dropped.length) this.drops.tell(dropped);
      this.changed();
    }

    private changed() {
      if (!this.apps.size()) return;
      const now = this.origins().join(',') + '#' + this.star;
      if (now === this.told) return;
      this.told = now;
      const reference = App.nameOf(this.star);
      if (!this.choosing) this.address.keep({ targets: [reference, ...[...this.names].filter((name) => name !== reference)].filter(Boolean) });
      this.changes.tell();
    }

    private byItself(act: () => void) {
      this.choosing = true;
      try { act(); } finally { this.choosing = false; }
    }

    /** App 이 붙고 떨어질 때: 적혀 있던 것 적용 · 대상 하나 이상 · 기준은 대상 안 · 다시 켠 App 은 새 꼬리표로 */
    private choose() {
      const list = this.apps.all();
      if (!list.length) return;
      let reference = '';
      for (const app of list) {
        if (this.applied.has(app.name)) continue;
        this.applied.add(app.name);
        if (this.saved.includes(app.name)) this.names.add(app.name);
        if (this.savedReference === app.name) reference = app.origin;
      }
      if (this.origins().every((origin) => this.passedOver(this.apps.get(origin)))) {
        const next = list.find((app) => !this.passedOver(app));
        if (next) this.names.clear();
        if (next || !this.origins().length) this.names.add((next ?? this.apps.get(this.star) ?? list[0]).name);
      }
      const current = this.apps.get(this.star);
      if (reference) this.setReference(reference);
      else if (!current || !this.names.has(current.name)) this.setReference(this.origins()[0]);
      else if (this.apps.originOf(current.name) !== this.star) this.setReference(this.apps.originOf(current.name));
      this.changed();
    }

    /** 저절로 고르지 않는 것: 받는 것이 없는 App (중계만 하는 router), 이 viz 자신 (사람이 골라 주소에 적힌 것이면 둔다). viz 의 소식이 로봇보다 먼저 온 날은 viz 가 ★ 로 남아 화면이 비었다 */
    private passedOver(app?: App) { return !app || app.silent || (app.origin === this.apps.self() && !this.address.values('targets').includes(app.name)); }
  }
  return TargetServiceImpl;
};
