// <srf-viz-map-scene>: the 2D view, seen from above. What is on it comes from the overlays, where it looks and who takes a press from MapSceneService
import { Inject } from '@dooboostore/simple-boot';
import { throttleTime } from '@dooboostore/core';
import { elementDefine, eventWindow, onConnectedAfter, onConnectedBefore, onConnectedBody, query, requestAnimationFrame } from '@dooboostore/simple-web-component';
import { AppReadout } from '../draw/AppReadout.ts';
import { AppTags } from '../draw/AppTags.ts';
import { Painter2d } from '../draw/Painter2d.ts';
import { AppService } from '../services/AppService.ts';
import { DisplayService } from '../services/DisplayService.ts';
import { DrawingService } from '../services/DrawingService.ts';
import { DrawnAppService } from '../services/DrawnAppService.ts';
import { FollowService } from '../services/FollowService.ts';
import { MapSceneService } from '../services/MapSceneService.ts';
import { OverlayService } from '../services/OverlayService.ts';
import { TargetService } from '../services/TargetService.ts';
import { Gestures } from '../utils/Gestures.ts';

export default (w: Window) => {
  const tagName = 'srf-viz-map-scene';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class MapScene extends w.HTMLElement implements Gestures.Screen {
    private scene!: MapSceneService;
    private overlays!: OverlayService;
    private displays!: DisplayService;
    private follow!: FollowService;
    private apps!: AppService;
    private targets!: TargetService;
    private drawn!: DrawnAppService;
    private drawing!: DrawingService;
    @query('canvas') private canvas!: HTMLCanvasElement;
    private context!: CanvasRenderingContext2D;
    private painter!: Painter2d;
    private tags!: AppTags;
    private readout!: AppReadout;
    private gestures!: Gestures;
    private cursor: { x: number; y: number } | null = null;

    @onConnectedBefore
    take(@Inject({ symbol: MapSceneService.SYMBOL }) scene: MapSceneService, @Inject({ symbol: OverlayService.SYMBOL }) overlays: OverlayService, @Inject({ symbol: DisplayService.SYMBOL }) displays: DisplayService,
      @Inject({ symbol: FollowService.SYMBOL }) follow: FollowService, @Inject({ symbol: AppService.SYMBOL }) apps: AppService, @Inject({ symbol: TargetService.SYMBOL }) targets: TargetService,
      @Inject({ symbol: DrawnAppService.SYMBOL }) drawn: DrawnAppService, @Inject({ symbol: DrawingService.SYMBOL }) drawing: DrawingService) {
      Object.assign(this, { scene, overlays, displays, follow, apps, targets, drawn, drawing });
    }

    @onConnectedBody
    render() { return '<canvas tabindex="0"></canvas>'; }

    @onConnectedAfter
    start() {
      const { canvas, scene, drawing, apps, targets, drawn } = this, context = this.context = canvas.getContext('2d')!;
      this.painter = new Painter2d(context, scene.camera, drawing);
      this.tags = new AppTags(context, drawing, apps, targets, drawn);
      this.readout = new AppReadout(context, drawing, apps, targets, drawn);
      this.gestures = new Gestures(canvas, this);
      canvas.addEventListener('wheel', (event) => this.onWheel(event), { passive: false });
      const rememberSoon = throttleTime(() => scene.remember(), 400);  // a wheel comes in a row
      for (const type of ['pointerup', 'pointercancel', 'wheel', 'dblclick']) canvas.addEventListener(type, rememberSoon);
      canvas.focus();
    }

    @eventWindow('pagehide')
    onLeave() { this.scene.remember(); }

    grab(event: PointerEvent): Gestures.Grab | 'done' | null {
      const { click } = this.scene, tool = click ? undefined : this.scene.tool();
      if (!click && !tool) return null;
      event.preventDefault();
      try { (click ?? tool!.down.bind(tool))(this.worldOf(event), event); } catch (error) { console.error('map tool', error); }
      return tool ? {
        move: (at) => tool.move(this.worldOf(at), at),
        up: (at) => { try { tool.up(this.worldOf(at), at); } finally { this.canvas.focus(); } },
        cancel: () => tool.cancel(),
      } : 'done';
    }

    drag(dx: number, dy: number) {
      this.follow.set(false);  // or the map would slide back
      this.scene.camera.pan(dx, dy);
    }

    pinch(ratio: number, middle: { x: number; y: number }) { this.scene.camera.zoom(ratio, this.inside(middle.x, middle.y)); }

    hover(event: PointerEvent) { this.cursor = this.worldOf(event); }

    private onWheel(event: WheelEvent) {
      event.preventDefault();
      this.scene.camera.zoom(event.deltaY < 0 ? 1.15 : 1 / 1.15, this.inside(event.clientX, event.clientY));
    }

    private inside(x: number, y: number) {
      const { left, top } = this.context.canvas.getBoundingClientRect();
      return { x: x - left, y: y - top };
    }

    private worldOf({ clientX, clientY }: MouseEvent) {
      const { x, y } = this.inside(clientX, clientY);
      return this.scene.camera.toWorld(x, y);
    }

    @requestAnimationFrame
    onFrame() {
      try { this.draw(); } catch (error) { console.error('render', error); }
      return true;
    }

    private draw() {
      const { context, scene, overlays } = this, { camera } = scene;
      if (!this.begin()) return;
      const connected = this.targets.isConnected();
      if (connected && this.follow.on() && !this.gestures.grabbed()) {  // a goal keeps the direction that was drawn
        const pose = (this.drawn.followed()?.state ?? this.drawing.state()).robotPose();
        if (pose) camera.follow(pose);
      }
      if (this.displays.isOn('grid')) this.painter.floor();
      if (!connected) return;
      const worldToScreen = (x: number, y: number) => camera.toScreen(x, y), { scale, width, height } = camera;
      const info = { worldToScreen, screenToWorld: (x: number, y: number) => camera.toWorld(x, y), view: camera, scale, width, height };
      scene.painter = this.painter;
      overlays.draw('order', (overlay) => overlay.draw2d?.(context, info));
      this.tags.draw(worldToScreen);
      this.readout.draw(this.cursor);
    }

    /** an empty canvas as large as its place. false: it is not to be seen */
    private begin() {
      const { context, scene: { camera } } = this, { canvas } = context, { clientWidth: width, clientHeight: height } = canvas, ratio = w.devicePixelRatio || 1;
      if (!width || !height) return false;
      const across = Math.floor(width * ratio), down = Math.floor(height * ratio);
      if (canvas.width !== across || canvas.height !== down) Object.assign(canvas, { width: across, height: down });
      Object.assign(camera, { width, height });
      context.setTransform(ratio, 0, 0, ratio, 0, 0);
      context.clearRect(0, 0, width, height);
      return true;
    }
  }

  return tagName;
};
