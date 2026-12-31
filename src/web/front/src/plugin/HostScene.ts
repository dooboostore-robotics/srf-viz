// host 의 2D · 3D: 겹쳐 그리는 표시, 그 안에서 쓰는 붓, 누르고 끄는 도구
import { Inject, Sim } from '@dooboostore/simple-boot';
import type { Painter2d } from '../draw/Painter2d.ts';
import type { Painter3d } from '../draw/Painter3d.ts';
import { type Camera, drawPoints, type Points } from '../draw/points3d.ts';
import { DisplayService } from '../services/DisplayService.ts';
import { DrawingService } from '../services/DrawingService.ts';
import { MapSceneService } from '../services/MapSceneService.ts';
import { OrbitSceneService } from '../services/OrbitSceneService.ts';
import { OverlayService } from '../services/OverlayService.ts';
import { TargetService } from '../services/TargetService.ts';
import { OrbitCamera } from '../models/OrbitCamera.ts';

export namespace HostScene {
  export const SYMBOL = Symbol.for('HostScene');
}
export type HostScene = InstanceType<ReturnType<typeof hostScene>>;

export default function hostScene(container: symbol) {
  @Sim({ symbol: HostScene.SYMBOL, container })
  class HostSceneImpl {
    constructor(@Inject({ symbol: OverlayService.SYMBOL }) readonly overlays: OverlayService, @Inject({ symbol: DisplayService.SYMBOL }) readonly displays: DisplayService, @Inject({ symbol: DrawingService.SYMBOL }) readonly drawing: DrawingService,
      @Inject({ symbol: MapSceneService.SYMBOL }) readonly map: MapSceneService, @Inject({ symbol: OrbitSceneService.SYMBOL }) readonly orbit: OrbitSceneService, @Inject({ symbol: TargetService.SYMBOL }) readonly targets: TargetService) {}

    face() {
      const { overlays, displays, drawing, map, orbit } = this;
      return {
        addOverlay: (overlay: SrfViz.Overlay) => overlays.add(overlay),
        /** 표시의 key → 켜짐 */
        settings: displays.settings,
        /** 지도 표시 (mapLayer) 를 누구의 것으로 그리나 (OverlayService.source) */
        setMapSource: (source?: string) => overlays.setSource(source),
        mapSource: () => overlays.source(),
        /** 표시의 draw2d · draw3d 안: 지금 그리는 App. 표시가 App 마다 쌓는 값 (지나온 길 …) 의 열쇠. null = App 구분이 없는 데이터 */
        drawingApp: () => { const app = drawing.app(); return app && { origin: app.origin, name: app.name, id: app.id }; },
        /** 2D 의 왼쪽 누르기를 통째로 맡는다. null = 놓는다 */
        captureMapClick: (callback: MapSceneService.Click | null) => { map.click = callback; },
        addMapTool: (tool: SrfViz.MapTool) => map.tools.add(tool),
        add3dTool: (tool: SrfViz.Tool3d) => orbit.tools.add(tool),
        /** 켜 둔 표시들이 모두 보이게 2D 를 맞춘다 (지도 load 직후 …) */
        fitMap: () => map.fit(),
        /** 붓: 표시의 draw2d · draw3d 안에서 부른다 */
        draw: {
          arrow2d: (...shape: Parameters<Painter2d['arrow']>) => map.painter?.arrow(...shape),
          grid2d: (...shape: Parameters<Painter2d['grid']>) => map.painter?.grid(...shape),
          grid3d: (...shape: Parameters<Painter3d['grid']>) => orbit.painter?.grid(...shape),
          box3d: (...shape: Parameters<Painter3d['box']>) => orbit.painter?.box(...shape),
          primitive3d: (...shape: Parameters<Painter3d['primitive']>) => orbit.painter?.primitive(...shape),
          mesh3d: (...shape: Parameters<Painter3d['mesh']>) => orbit.painter?.mesh(...shape),
          /** 3D 의 표시 몇 개 (key 들) 를 자기 캔버스 · 카메라를 가진 탭에도: 켜고 끄기 · 모양은 3D 와 같다. frame = 그 카메라가 재는 자리 (평평하게 놓인 base_link …) */
          layers3d: (context: CanvasRenderingContext2D, keys: string[], seen: { camera: Camera; width: number; height: number }, frame: string) => this.layers3d(context, keys, seen, frame),
        },
      };
    }

    private layers3d(context: CanvasRenderingContext2D, keys: string[], { camera, width, height }: { camera: Camera; width: number; height: number }, frame: string) {
      const { drawing, orbit, targets } = this, at = drawing.state().frameTransform(frame);
      if (!at) return;
      const c = Math.cos(at.yaw), s = Math.sin(at.yaw);
      const moved = {
        ...camera, yaw: camera.yaw + at.yaw,
        tx: at.x + c * camera.tx - s * camera.ty, ty: at.y + s * camera.tx + c * camera.ty, tz: (at.z || 0) + (camera.tz || 0),
      }, eye = Object.assign(new OrbitCamera(), moved, { width, height });
      const view = { width, height, camera: moved, app: drawing.app()?.origin ?? targets.reference() };
      const info = { ...view, project3d: (x: number, y: number, z: number) => eye.project(x, y, z), drawPoints: (points: Points) => drawPoints(context, points, { ...view, pointScale: orbit.pointScale }) };
      for (const overlay of this.overlays.sorted('order3d')) if (overlay.key && keys.includes(overlay.key) && this.displays.settings[overlay.key]) overlay.draw3d?.(context, info);
    }
  }
  return HostSceneImpl;
}
