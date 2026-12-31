// <srf-viz-orbit-scene>: the 3D view. What stands in it comes from the overlays, where it looks from and who takes a press from OrbitSceneService
import { Inject } from '@dooboostore/simple-boot';
import { throttleTime } from '@dooboostore/core';
import { elementDefine, eventBlurWindow, eventVisibilitychangeDocument, eventWindow, onConnectedAfter, onConnectedBefore, onConnectedBody, query, requestAnimationFrame } from '@dooboostore/simple-web-component';
import { AppReadout } from '../draw/AppReadout.ts';
import { AppTags } from '../draw/AppTags.ts';
import { Painter3d } from '../draw/Painter3d.ts';
import { drawPoints } from '../draw/points3d.ts';
import type { View } from '../models/View.ts';
import { AppService } from '../services/AppService.ts';
import { DrawingService } from '../services/DrawingService.ts';
import { DrawnAppService } from '../services/DrawnAppService.ts';
import { FollowService } from '../services/FollowService.ts';
import { OrbitSceneService } from '../services/OrbitSceneService.ts';
import { OverlayService } from '../services/OverlayService.ts';
import { TargetService } from '../services/TargetService.ts';
import { clearCanvas } from '../utils/canvas.ts';
import { Gestures } from '../utils/Gestures.ts';

const PAGE_KEYS: Record<string, number> = { PageUp: 0.5, PageDown: -0.5 };  // m

export default (w: Window) => {
  const tagName = 'srf-viz-orbit-scene';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class OrbitScene extends w.HTMLElement implements Gestures.Screen {
    /** the view it stands in (ViewPanels) */
    view!: View;
    private scene!: OrbitSceneService;
    private overlays!: OverlayService;
    private follow!: FollowService;
    private apps!: AppService;
    private targets!: TargetService;
    private drawn!: DrawnAppService;
    private drawing!: DrawingService;
    @query('canvas') private canvas!: HTMLCanvasElement;
    private context!: CanvasRenderingContext2D;
    private painter!: Painter3d;
    private tags!: AppTags;
    private readout!: AppReadout;
    private gestures?: Gestures;

    @onConnectedBefore
    take(@Inject({ symbol: OrbitSceneService.SYMBOL }) scene: OrbitSceneService, @Inject({ symbol: OverlayService.SYMBOL }) overlays: OverlayService, @Inject({ symbol: FollowService.SYMBOL }) follow: FollowService,
      @Inject({ symbol: AppService.SYMBOL }) apps: AppService, @Inject({ symbol: TargetService.SYMBOL }) targets: TargetService, @Inject({ symbol: DrawnAppService.SYMBOL }) drawn: DrawnAppService,
      @Inject({ symbol: DrawingService.SYMBOL }) drawing: DrawingService) {
      Object.assign(this, { scene, overlays, follow, apps, targets, drawn, drawing });
    }

    @onConnectedBody
    render() { return '<canvas></canvas>'; }

    @onConnectedAfter
    start() {
      const { canvas, scene, drawing, apps, targets, drawn } = this, context = this.context = canvas.getContext('2d')!;
      this.painter = new Painter3d(context, scene.camera, drawing);
      this.tags = new AppTags(context, drawing, apps, targets, drawn);
      this.readout = new AppReadout(context, drawing, apps, targets, drawn);
      this.gestures = new Gestures(canvas, this);
      this.view.visibility.subscribe(() => this.letGo());
      canvas.addEventListener('contextmenu', (event) => event.preventDefault());  // the right button shifts
      canvas.addEventListener('wheel', (event) => this.onWheel(event), { passive: false });
      canvas.addEventListener('dblclick', () => this.onHome());
      const rememberSoon = throttleTime(() => scene.remember(), 400);  // a wheel comes in a row
      for (const type of ['pointerup', 'pointercancel', 'wheel', 'dblclick']) canvas.addEventListener(type, rememberSoon);
    }

    @eventWindow('pagehide')
    onLeave() { this.scene.remember(); }

    /** a goal that nobody sees any more does not go */
    @eventBlurWindow
    @eventVisibilitychangeDocument
    letGo() { this.gestures?.letGo(); }

    grab(event: PointerEvent): Gestures.Grab | null {
      const { tools } = this.scene, tool = tools.hold((one) => one.down(this.pointerOf(event), event));
      return tool ? {
        move: (at) => tool.move(this.pointerOf(at), at),
        up: (at) => { try { tool.up(this.pointerOf(at), at); } finally { tools.release(); } },
        cancel: () => { try { tool.cancel(); } finally { tools.release(); } },
      } : null;
    }

    drag(dx: number, dy: number, { button, shiftKey }: PointerEvent) {
      if (button === 2 || shiftKey) this.pan(dx, dy);
      else this.scene.camera.turn(dx, dy);
    }

    pinch(ratio: number, _: unknown, dx: number, dy: number) {
      this.scene.camera.zoom(1 / ratio);
      this.pan(dx, dy);
    }

    private pan(dx: number, dy: number) {
      this.scene.camera.pan(dx, dy);
      this.follow.set(false);  // or it would slide back
    }

    private onWheel(event: WheelEvent) {
      const { camera } = this.scene;
      event.preventDefault();
      if (event.shiftKey) camera.raise((event.deltaY || event.deltaX) < 0 ? 0.25 : -0.25);
      else camera.zoom(event.deltaY < 0 ? 0.9 : 1.1);
    }

    private onHome() {
      this.scene.camera.home();
      this.follow.set(true);
    }

    /** the height of a drone */
    @eventWindow('keydown')
    onKey(event: KeyboardEvent) {
      const dz = PAGE_KEYS[event.key];
      if (!dz || !this.isSeen() || (event.target as Partial<Element>).matches?.('input, select, textarea')) return;
      event.preventDefault();
      this.scene.camera.raise(dz);
    }

    @eventWindow('keyup')
    onKeyUp({ key }: KeyboardEvent) { if (PAGE_KEYS[key] && this.isSeen()) this.scene.remember(); }

    private isSeen() { return Boolean(this.context?.canvas.clientWidth); }

    private pointerOf({ clientX, clientY }: MouseEvent) {
      const { left, top } = this.context.canvas.getBoundingClientRect();
      return this.scene.camera.pointer(clientX - left, clientY - top);
    }

    @requestAnimationFrame
    onFrame() {
      try { this.draw(); } catch (error) { console.error('render', error); }
      return true;
    }

    private draw() {
      const { context, scene, drawing, painter } = this, { camera, pointScale } = scene, size = clearCanvas(context);
      if (!size) return;
      Object.assign(camera, size);
      const connected = this.targets.isConnected();
      if (connected && this.follow.on()) {
        const state = this.drawn.followed()?.state ?? drawing.state(), pose = state.robotPose();
        if (pose) camera.follow(pose, state.robotHeight());
      }
      painter.floor();
      if (!connected) return;
      const project3d = (x: number, y: number, z: number) => camera.project(x, y, z);
      scene.painter = painter;
      this.overlays.draw('order3d', (overlay) => {
        const view = { camera, ...size, app: drawing.app()?.origin };
        overlay.draw3d?.(context, { ...view, project3d, drawPoints: (points) => drawPoints(context, points, { ...view, pointScale }) });
      });
      this.tags.draw(project3d);
      this.readout.draw();
    }
  }

  return tagName;
};
