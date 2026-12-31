// 2D 화면: 어디를 보나 (주소의 cam2), 그 위를 누르고 끄는 도구. 그리고 누르는 것은 components/MapScene.ts
import { Inject, Sim } from '@dooboostore/simple-boot';
import type { ConstructorType } from '@dooboostore/core';
import type { Painter2d } from '../draw/Painter2d.ts';
import { MapCamera } from '../models/MapCamera.ts';
import { AddressRepository } from '../repositories/AddressRepository.ts';
import { FollowService } from './FollowService.ts';
import { OverlayService } from './OverlayService.ts';

export namespace MapSceneService {
  export const SYMBOL = Symbol.for('MapSceneService');
  export type Click = (world: MapCamera.Spot, event: PointerEvent) => void;
}

export interface MapSceneService {
  readonly camera: MapCamera;
  /** 그리고 있는 화면의 붓: 표시의 draw2d 안에서 쓴다 */
  painter: Painter2d | null;
  /** 왼쪽 누르기를 통째로 맡은 것 (표식 찍기 · 구역 그리기). 도구보다 먼저다 */
  click: MapSceneService.Click | null;
  /** 돌려주는 것을 부르면 뗀다 */
  addTool(tool: SrfViz.MapTool): () => void;
  /** 지금 누르면 받을 도구 */
  tool(): SrfViz.MapTool | undefined;
  /** 켜 둔 표시들이 모두 보이게. 따라가기는 꺼진다. 표시가 없으면 원점을 본다 */
  fit(): void;
  /** 보는 자리를 주소에 남긴다. 따라가는 동안에는 배율만: 가운데는 로봇이 정한다 */
  remember(): void;
}

export default (container: symbol): ConstructorType<MapSceneService> => {
  @Sim({ symbol: MapSceneService.SYMBOL, container })
  class MapSceneServiceImpl implements MapSceneService {
    readonly camera = new MapCamera();
    painter: Painter2d | null = null;
    click: MapSceneService.Click | null = null;
    private tools: SrfViz.MapTool[] = [];

    constructor(@Inject({ symbol: AddressRepository.SYMBOL }) private readonly address: AddressRepository, @Inject({ symbol: FollowService.SYMBOL }) private readonly following: FollowService,
      @Inject({ symbol: OverlayService.SYMBOL }) private readonly overlays: OverlayService) {
      const [scale, cx = 0, cy = 0] = address.numbers('cam2');
      if (scale !== undefined) this.camera.look(scale, cx, cy);
      following.changes.subscribe(() => this.remember());
    }

    addTool(tool: SrfViz.MapTool) {
      this.tools.push(tool);
      return () => { this.tools = this.tools.filter((one) => one !== tool); };
    }

    tool() { return this.tools.find((tool) => { try { return tool.active?.(); } catch { return false; } }); }

    fit() {
      const box = this.overlays.bounds();
      if (!box) return this.camera.look(60, 0, 0);
      this.camera.fit(box);
      this.following.set(false);
    }

    remember() {
      const { scale, cx, cy } = this.camera, middle = this.following.on() ? [] : [cx, cy].map(round);
      const seen = [round(scale), ...(middle.some(Boolean) ? middle : [])].join(',');
      this.address.keep({ cam2: seen === '60' ? [] : [seen] });
    }
  }
  return MapSceneServiceImpl;
};

const round = (value: number) => +value.toFixed(3);
