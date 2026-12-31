// 대상 (명령을 같이 받는 App 들) 과 기준 ★ (화면 · 따라가기 · 한 App 에게만 가는 명령). core::Robots 와 같은 규칙
//   App 이 있으면 대상은 하나 이상, 기준은 대상 안. 이름으로 고른다: 다시 켠 App (id 다름) 도 그대로 대상이다
//   사람이 고른 것만 주소에 적는다 (targets=기준&targets=나머지…). 저절로 고른 것은 적지 않는다
import { Inject, Sim } from '@dooboostore/simple-boot';
import { Subject, type ConstructorType, type Observable } from '@dooboostore/core';
import { App } from '../models/App.ts';
import { AddressRepository } from '../repositories/AddressRepository.ts';
import { t, tr } from '../utils/i18n.ts';
import { AppService } from './AppService.ts';
import { NoticeService } from './NoticeService.ts';

const CHOICE_MS = 1500;  // 기준을 고르는 데 걸리는 0.5 초보다 넉넉히

export namespace TargetService {
  export const SYMBOL = Symbol.for('TargetService');
}

export interface TargetService {
  /** 한 번, 화면이 켜지고 주소가 열린 뒤: 주소의 대상을 읽고 고르기 시작한다 */
  start(): void;
  /** 기준 ★ 의 꼬리표. '' = 아직 없다 */
  reference(): string;
  /** 보낼 곳이 정해졌나. false = App 은 붙었는데 기준 ★ 을 아직 안 골랐다 (0.5 초 안): 꼬리표 없이 내면 모두에게 간다 */
  chosen(): boolean;
  /** 보낼 곳이 정해져 있으면 바로 (같은 자리에서), 아니면 정해질 때 부른 차례대로 send 를 부른다. 끝내 안 정해지거나 그 사이 연결이 끊기면 보내지 않고 거절한다 */
  whenChosen<Response>(send: () => Promise<Response>): Promise<Response>;
  /** 기다리던 것 (whenChosen) 을 모두 거절한다: 취소나 멈춤이 먼저 나가고 목표가 그 뒤에 나가지 않게 */
  refuseWaiting(): void;
  /** 사람이 화면으로 로봇을 부리고 있다: 저절로 뽑힌 App 이 이제 물러나지 않고, 주소에 적혀 있던 것은 끝난다. 목표를 받은 로봇이 대상에서 빠지면 취소 · 정지가 다른 로봇에게 간다.
   *  명령마다 부르지 않는다 (새 플러그인이 빠뜨린다): 보기 · 패널을 누를 때 (ViewerPage) 와 움직이는 것을 낼 때 (CommandService.send) */
  commanded(): void;
  /** 기준 ★ 이 없거나, 이 App 안에서 냈거나, 기준 ★ 이 낸 것 */
  fromReference(origin: string): boolean;
  /** 대상들의 꼬리표 */
  origins(): string[];
  /** 대상이 아니면 대상에도 넣는다. 이름만 주면 그 이름의 첫 App */
  setReference(key?: string): void;
  /** 대상에 넣고 뺀다. 하나 남은 대상은 못 뺀다: 그렇다고 알린다 */
  set(origin: string, on: boolean): void;
  /** 이 App 만 대상 + 기준 ★ */
  only(origin: string): void;
  all(): void;
  /** 기준 ★ 만 남긴다 */
  none(): void;
  /** 기준이 바뀌었다 (꼬리표) */
  readonly references: Observable<string>;
  /** 대상이나 기준이 바뀌었다 */
  readonly changes: Observable<void>;
  /** 사람이 대상에서 뺐다 (꼬리표들): 움직이고 있으면 세워야 한다 */
  readonly drops: Observable<string[]>;
  /** 기준 ★ 의 것이 오고 있나 (기준이 없으면 아무 App 의 것) */
  isConnected(): boolean;
  /** '★ robot1 +1': 기준과 나머지 대상의 수. '' = 아직 없다 */
  text(): string;
  readonly connections: Observable<boolean>;
}

export default (container: symbol): ConstructorType<TargetService> => {
  @Sim({ symbol: TargetService.SYMBOL, container })
  class TargetServiceImpl implements TargetService {
    private readonly names = new Set<string>();
    private star = '';
    private saved: string[] = [];                  // 주소에 적혀 있던 대상
    private savedReference = '';                   // 그 가운데 기준. 사람이 고르면 비운다: 나중에 붙어도 바꾸지 않는다
    private standIn = '';                          // 아무도 고르지 않았는데 대상이 된 App 의 이름. '' = 없다 · 사람이 골랐다 · 부렸다
    private readonly applied = new Set<string>();  // 적혀 있던 것을 이미 적용한 이름 (붙을 때 한 번)
    private choosing = false;                      // 저절로 고르는 중
    private told = '';
    private readonly waiting = new Set<{ go(): void; refuse(): void }>();  // 기준이 정해지기를 기다리는 부르기 (부른 차례)
    private connected = false;
    readonly references = new Subject<string>();
    readonly changes = new Subject<void>();
    readonly drops = new Subject<string[]>();
    readonly connections = new Subject<boolean>();

    constructor(@Inject({ symbol: AppService.SYMBOL }) private readonly apps: AppService, @Inject({ symbol: AddressRepository.SYMBOL }) private readonly address: AddressRepository,
      @Inject({ symbol: NoticeService.SYMBOL }) private readonly notices: NoticeService) {
      apps.replaced.subscribe(({ old, fresh }) => { if (this.star === old.origin) this.byItself(() => this.setReference(fresh.origin)); });
      apps.received.subscribe((origin) => { if (this.fromReference(origin)) this.connect(true); });
      apps.robot.subscribe((connected) => this.connect(connected));
      apps.cleared.subscribe(() => {
        if (this.star) this.apps.of(this.star);  // 떨어져 있는 동안에도 목록에 둔다
        this.connect(false);
        this.refuseWaiting();  // 끊기기 전의 명령이 다시 붙은 뒤에 나가면 안 된다
      });
    }

    start() {
      this.readSaved();
      setInterval(() => this.byItself(() => this.choose()), 500);
    }

    reference() { return this.star; }
    chosen() { return Boolean(this.star) || !this.apps.size(); }
    whenChosen<Response>(send: () => Promise<Response>) {
      if (this.chosen()) return send();
      return new Promise<Response>((resolve, reject) => {
        const over = () => {
          clearTimeout(timer);
          this.waiting.delete(call);
        };
        const call = {
          go: () => {
            over();
            try { resolve(send()); } catch (error) { reject(error); }
          },
          refuse: () => {
            over();
            reject(new Error(tr('srf-viz.viewer.no_target_yet_try_again')));
          },
        };
        const timer = setTimeout(call.refuse, CHOICE_MS);
        this.waiting.add(call);
      });
    }
    refuseWaiting() { for (const call of [...this.waiting]) call.refuse(); }
    commanded() {
      if (!this.star) this.byItself(() => this.choose());  // 고르기를 기다리지 않는다: 지금 누른 것이 갈 App
      if (this.passedOver(this.apps.get(this.star))) return;  // 아직 부릴 로봇이 없다
      this.savedReference = '';  // ★ 도 그대로: 옮겨 가면 취소 · 팔 멈추기가 다른 로봇에게 간다
      this.picked();
    }
    fromReference(origin: string) { return !this.star || !origin || origin === this.star; }
    origins() { return [...new Set([...this.names].map((name) => this.apps.originOf(name)).filter(Boolean))].sort(); }

    setReference(key = '') {
      if (!this.choosing) {
        this.picked();
        this.savedReference = '';
      }
      const origin = this.apps.resolve(key);
      if (origin === this.star) {
        if (origin) this.changed();  // 그대로여도 고른 것이다: 주소에
        return;
      }
      this.star = origin;
      const app = origin ? this.apps.of(origin) : null;
      if (app) this.names.add(app.name);
      if (origin) for (const call of [...this.waiting]) call.go();  // 알리기 전에: 들은 곳이 부르는 것이 앞지르지 않게
      this.connect(!app || app.state.latest.size > 0);
      this.references.next(origin);
      this.changed();
    }

    set(origin: string, on: boolean) {
      const name = App.nameOf(origin);
      this.picked();
      if (on) this.names.add(name);
      else {
        if (!this.names.has(name)) return;
        if (this.origins().length <= 1) return this.notices.show(t('srf-viz.viewer.at_least_one_target_is'));
        const driven = this.apps.originOf(name);  // 이름이 같은 App 이 둘이면 origin 은 몰던 쪽이 아닐 수 있다
        this.names.delete(name);
        this.drops.next([driven || origin]);
        if (App.nameOf(this.star) === name) this.setReference(this.origins()[0]);
      }
      this.changed();
    }

    only(origin: string) {
      this.setReference(origin);
      this.keepOnly(origin);
    }
    all() {
      this.picked();
      for (const app of this.apps.all()) if (!app.silent) this.names.add(app.name);
      this.changed();
    }
    none() { this.keepOnly(this.star); }

    isConnected() { return this.connected; }
    text() {
      const others = this.origins().length - 1;
      return this.star ? `★ ${this.apps.label(this.star)}${others > 0 ? ` +${others}` : ''}` : '';
    }

    private connect(connected: boolean) {
      if (connected === this.connected) return;
      this.connected = connected;
      this.connections.next(connected);
    }

    /** 사람이 골랐거나 부렸다. 저절로 뽑힌 App 이 있던 자리면 적혀 있던 것은 끝난다: 남기면 나중에 붙어 같이 움직인다 */
    private picked() {
      if (this.standIn) this.forgetSaved();
      this.standIn = '';
    }
    private forgetSaved() {
      this.saved = [];
      this.savedReference = '';
    }

    private keepOnly(origin: string) {
      this.standIn = '';
      this.forgetSaved();
      const dropped = this.origins().filter((other) => other !== origin);
      this.names.clear();
      if (origin) this.names.add(App.nameOf(origin));
      if (dropped.length) this.drops.next(dropped);
      this.changed();
    }

    private changed() {
      if (!this.apps.size()) return;
      const reference = App.nameOf(this.star);
      if (!this.choosing) this.address.keep({ targets: [reference, ...[...this.names].filter((name) => name !== reference)].filter(Boolean) });
      const now = this.origins().join(',') + '#' + this.star;
      if (now === this.told) return;
      this.told = now;
      this.changes.next();
    }

    private readSaved() {
      this.saved = this.address.values('targets');
      this.savedReference = this.saved[0] ?? '';
      this.applied.clear();
    }

    private byItself(act: () => void) {
      this.choosing = true;
      try { act(); } finally { this.choosing = false; }
    }

    /** App 이 붙고 떨어질 때: 적혀 있던 것 적용 · 대상 하나 이상 · 기준은 대상 안 · 다시 켠 App 은 새 꼬리표로 */
    private choose(again = false): void {
      const list = this.apps.all();
      if (!list.length) return;
      let reference = '';
      for (const app of list) {
        if (this.applied.has(app.name)) continue;
        this.applied.add(app.name);
        if (this.saved.includes(app.name)) {
          this.names.delete(this.standIn);  // 고르지 않은 로봇이 명령을 같이 받지 않게
          this.standIn = '';
          this.names.add(app.name);
        }
        if (this.savedReference === app.name) reference = app.origin;
      }
      if (this.origins().every((origin) => this.passedOver(this.apps.get(origin)))) {
        const next = list.find((app) => !this.passedOver(app)), moves = next && !again && this.origins().length;
        if (next) this.names.clear();
        if (moves) {  // 부린 것은 그 App 이었다: 적혀 있던 것이 다시 산다
          this.readSaved();
          return this.choose(true);
        }
        if (next || !this.origins().length) {
          const { name } = next ?? this.apps.get(this.star) ?? list[0];
          this.names.add(name);
          this.standIn = this.saved.includes(name) ? '' : name;
        }
      }
      const current = this.apps.get(this.star);
      if (reference) this.setReference(reference);
      else if (!current || !this.names.has(current.name)) this.setReference(this.origins()[0]);
      else if (this.apps.originOf(current.name) !== this.star) this.setReference(this.apps.originOf(current.name));
      this.changed();
    }

    /** 저절로 고르지 않는 것: 받는 것이 없는 App (중계만 하는 router), 이 viz 자신. viz 의 소식이 로봇보다 먼저 온 날은 viz 가 ★ 로 남아 화면이 비었다.
     *  사람이 고른 것 (주소에 적힌 것) 과 부린 로봇은 둔다: 다시 켜는 동안 받는 것이 잠깐 없는데, 그때 옮기면 누르고 있던 것이 다른 로봇에게 간다 */
    private passedOver(app?: App) {
      if (!app) return true;
      if (this.address.values('targets').includes(app.name)) return false;
      const used = this.names.has(app.name) && app.name !== this.standIn && this.apps.hasReceived(app.name);
      return app.origin === this.apps.self() || (app.silent && !used);
    }
  }
  return TargetServiceImpl;
};
