// 2D · 3D 에 겹쳐 그리는 표시들 (지도 · 경로 · scan · 로봇 …): 무엇이 있고, 어떤 차례로, 어느 App 의 것으로 그리나. 켜고 끄기는 DisplayService
import { Inject, Sim } from '@dooboostore/simple-boot';
import { Subject, type ConstructorType, type Observable } from '@dooboostore/core';
import type { App } from '../models/App.ts';
import { AppService } from './AppService.ts';
import { DisplayService } from './DisplayService.ts';
import { DrawingService } from './DrawingService.ts';
import { DrawnAppService } from './DrawnAppService.ts';

export namespace OverlayService {
  export const SYMBOL = Symbol.for('OverlayService');
  /** 차례를 적은 칸: 2D · 3D */
  export type Order = 'order' | 'order3d';
  export type Bounds = NonNullable<ReturnType<NonNullable<SrfViz.Overlay['bounds']>>>;
}

export interface OverlayService {
  /** 더한 차례로 */
  all(): SrfViz.Overlay[];
  /** key 가 처음 보는 것이면 켜고 끄기도 생긴다. 돌려주는 것을 부르면 뺀다 */
  add(overlay: SrfViz.Overlay): () => void;
  /** 그리는 차례로: 작은 것 먼저 (지도 10 · costmap 20 · 경로 30 · scan 40 · TF 45 · 로봇 80, 안 적으면 60). 같으면 더한 차례 */
  sorted(order: OverlayService.Order): SrfViz.Overlay[];
  /** 켜 둔 표시를 그 차례로, 표시마다 모든 App 의 것으로 부른다: 지도를 다 깐 뒤에 로봇이 온다. App 마다 다 그리면 뒤 App 의 지도가 앞 로봇을 가린다. 하나가 실패해도 나머지는 그린다 */
  draw(order: OverlayService.Order, one: (overlay: SrfViz.Overlay) => void): void;
  /** 켜 둔 표시들이 준 bounds() 를 모두 담는 네모. null = 아무도 안 주었다 */
  bounds(): OverlayService.Bounds | null;
  /** 지도 표시 (mapLayer) 를 누구의 것으로 그리나. undefined = App 마다 자기 지도, 꼬리표 = 그 App 의 것만 (그리지 않는 App 이어도), 'static' = 그리지 않는다 (받아 온 지도를 once 표시가 그린다) */
  source(): string | undefined;
  setSource(source?: string): void;
  /** 표시가 늘거나 줄었다 */
  readonly changes: Observable<void>;
}

export default (container: symbol): ConstructorType<OverlayService> => {
  @Sim({ symbol: OverlayService.SYMBOL, container })
  class OverlayServiceImpl implements OverlayService {
    private overlays: SrfViz.Overlay[] = [];
    private mapSource?: string;
    readonly changes = new Subject<void>();

    constructor(@Inject({ symbol: DisplayService.SYMBOL }) private readonly displays: DisplayService, @Inject({ symbol: DrawnAppService.SYMBOL }) private readonly drawn: DrawnAppService,
      @Inject({ symbol: DrawingService.SYMBOL }) private readonly drawing: DrawingService, @Inject({ symbol: AppService.SYMBOL }) private readonly apps: AppService) {}

    all() { return [...this.overlays]; }

    add(overlay: SrfViz.Overlay) {
      const { key, label, topics, visible } = overlay;
      if (key && !this.displays.has(key)) this.displays.add({ key, label: label || key, topics }, visible !== false);
      this.overlays.push(overlay);
      this.changes.next();
      return () => {
        this.overlays = this.overlays.filter((one) => one !== overlay);
        this.changes.next();
      };
    }

    sorted(order: OverlayService.Order) {
      const rank = (overlay: SrfViz.Overlay) => overlay[order] ?? overlay.order ?? 60;
      return this.all().sort((a, b) => rank(a) - rank(b));
    }

    draw(order: OverlayService.Order, one: (overlay: SrfViz.Overlay) => void) {
      const drawn = this.drawn.all();
      for (const overlay of this.sorted(order)) {
        const draw = () => { try { one(overlay); } catch (error) { console.error('overlay', error); } };
        const drawIfOn = () => { if (this.isOn(overlay)) draw(); };
        if (overlay.once) drawIfOn();
        else for (const app of this.appsOf(overlay, drawn)) this.drawing.withApp(app, drawIfOn);
      }
    }

    bounds() {
      let box: OverlayService.Bounds | null = null;
      for (const overlay of this.overlays) {
        const one = this.boundsOf(overlay);
        if (!one || ![one.minX, one.minY, one.maxX, one.maxY].every(Number.isFinite)) continue;
        box = box ? { minX: Math.min(box.minX, one.minX), minY: Math.min(box.minY, one.minY), maxX: Math.max(box.maxX, one.maxX), maxY: Math.max(box.maxY, one.maxY) } : one;
      }
      return box;
    }

    source() { return this.mapSource; }
    setSource(source?: string) { this.mapSource = source || undefined; }

    private isOn({ key }: SrfViz.Overlay) { return !key || this.displays.settings[key]; }

    private boundsOf(overlay: SrfViz.Overlay) {
      try { return this.isOn(overlay) ? overlay.bounds?.() : null; } catch (error) { console.error('bounds', error); return null; }
    }

    private appsOf({ mapLayer }: SrfViz.Overlay, drawn: (App | null)[]) {
      if (!mapLayer || this.mapSource === undefined || !this.apps.size()) return drawn;
      const app = this.apps.get(this.mapSource);
      return app ? [app] : [];
    }
  }
  return OverlayServiceImpl;
};
