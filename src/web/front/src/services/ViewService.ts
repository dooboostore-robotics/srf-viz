// 가운데 화면들 (탭): 무엇이 있고, 어느 것이 열려 있고, 무엇을 보고 있나. 화면에 두는 것은 ViewPanels (자리) · ViewTabs (탭) · ViewTools (도구 줄)
//   주소: view = 보는 것, views = 처음과 다르게 열고 닫은 것
import { Inject, Sim } from '@dooboostore/simple-boot';
import { Subject, type ConstructorType, type Observable } from '@dooboostore/core';
import { View } from '../models/View.ts';
import { AddressRepository } from '../repositories/AddressRepository.ts';
import { ViewRepository } from '../repositories/ViewRepository.ts';
import { t, type Said } from '../utils/i18n.ts';
import { NoticeService } from './NoticeService.ts';

const TITLES = { map: '2D', '3d': '3D' };

export namespace ViewService {
  export const SYMBOL = Symbol.for('ViewService');
  /** scene 없음: 2D · 3D 의 오른쪽 아래 상자 (components/ViewMap.ts), '3d': 3D 의 점 크기 줄 (components/SceneControls.ts) */
  export interface Control { element: HTMLElement; scene?: '3d' }
}

export interface ViewService {
  /** 한 번: 게이트웨이가 정한 2D · 3D 를 더하고, 플러그인이 오는 동안 2D 를 본다 */
  start(): Promise<void>;
  /** 한 번, 플러그인의 화면까지 모두 있을 때: 주소가 말한 것, 없으면 열린 첫 화면을 본다. 이제부터 보는 것을 주소에 남긴다 */
  begin(): void;
  /** 더한 차례로, 닫힌 것도 */
  all(): View[];
  get(id: string): View | undefined;
  /** 보고 있는 것 */
  active(): View | null;
  /** 같은 id 가 있으면 있던 것을 준다. 전에 닫아 둔 것은 닫힌 채 */
  add(options: View.Options): View;
  remove(id: string): void;
  /** 닫힌 것은 그대로 둔다 */
  activate(id: string): void;
  open(id: string, activate?: boolean): void;
  /** 열린 마지막 하나는 닫지 않고 알린다 */
  close(id: string): void;
  rename(id: string, title: Said): void;
  /** 2D · 3D 의 안내 줄 끝에 붙는 글들 */
  hints(): Said[];
  addHint(text: Said): void;
  /** 화면 위에 얹는다 */
  addControl(element: HTMLElement, scene?: '3d'): void;
  readonly controls: Observable<ViewService.Control>;
  /** 더하고 빼고, 열고 닫고, 이름이나 보는 것이 바뀌었다 */
  readonly changes: Observable<void>;
  /** 이 화면을 본다 (보고 있던 것을 또 골라도). null = 남은 것이 없다. 이 다음에 화면마다 visibility 로 안다 */
  readonly activated: Observable<View | null>;
}

export default (container: symbol): ConstructorType<ViewService> => {
  @Sim({ symbol: ViewService.SYMBOL, container })
  class ViewServiceImpl implements ViewService {
    private readonly views = new Map<string, View>();
    private readonly notes: Said[] = [];
    private seen: View | null = null;
    private begun = false;
    readonly changes = new Subject<void>();
    readonly controls = new Subject<ViewService.Control>();
    readonly activated = new Subject<View | null>();

    constructor(@Inject({ symbol: AddressRepository.SYMBOL }) private readonly address: AddressRepository, @Inject({ symbol: ViewRepository.SYMBOL }) private readonly files: ViewRepository,
      @Inject({ symbol: NoticeService.SYMBOL }) private readonly notices: NoticeService) {}

    async start() {
      const builtin = await this.files.builtin();
      for (const scene of ['map', '3d'] as const) if (builtin.includes(scene)) this.add({ id: scene, title: TITLES[scene], tools: true, scene });
      this.activate('map');
    }

    begin() {
      this.activate(this.address.values('view')[0]);
      if (!this.seen) this.next();  // 주소에 없거나, 그것이 닫혀 있다
      this.begun = true;
      this.remember();
    }

    all() { return [...this.views.values()]; }
    get(id: string) { return this.views.get(id); }
    active() { return this.seen; }

    add(options: View.Options) {
      if (!options.id) throw new Error('addView: an id is needed');
      const known = this.views.get(options.id);
      if (known) return known;
      const view = new View(options, this);
      view.closed = view.closable && !this.address.isOn('views', view.key, view.standardOpen);
      this.views.set(view.id, view);
      this.changes.next();
      return view;
    }

    remove(id: string) {
      const view = this.views.get(id);
      if (!view) return;
      this.views.delete(id);
      this.changes.next();
      view.show(false);
      if (this.seen === view) this.next();
      this.remember();
    }

    activate(id: string) {
      const view = this.views.get(id);
      if (view && !view.closed) this.look(view);
    }

    open(id: string, activate = true) {
      this.turn(this.views.get(id), false);
      if (activate) this.activate(id);
    }

    close(id: string) {
      const view = this.views.get(id);
      if (!view?.closable) return;
      if (this.all().some((other) => other !== view && !other.closed)) this.turn(view, true);
      else this.notices.show(t('srf-viz.common.the_last_view_stays_open'));
    }

    rename(id: string, title: Said) {
      const view = this.views.get(id);
      if (!view) return;
      view.title = title;
      this.changes.next();
    }

    hints() { return this.notes; }
    addHint(text: Said) {
      this.notes.push(text);
      this.changes.next();
    }
    addControl(element: HTMLElement, scene?: '3d') { this.controls.next({ element, scene }); }

    private turn(view: View | undefined, closed: boolean) {
      if (!view || view.closed === closed) return;
      view.closed = closed;
      this.address.keep({ views: this.address.switched('views', [{ key: view.key, on: !closed, standard: view.standardOpen }]) });
      this.changes.next();
      if (closed && this.seen === view) this.next();
      this.remember();
    }

    private next() { this.look(this.all().find((view) => !view.closed) ?? null); }

    private look(view: View | null) {
      this.seen = view;
      this.remember();
      this.changes.next();
      this.activated.next(view);
      for (const other of this.all()) if (other !== this.seen) other.show(false);  // 떠난 것부터
      this.seen?.show(true);
    }

    private remember() { if (this.begun) this.address.keep({ view: this.seen ? [this.seen.id] : [] }); }
  }
  return ViewServiceImpl;
};
