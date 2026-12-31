/**
 * Global types of the web viewer
 */
declare global {
  interface Window {
    HTMLElement: typeof HTMLElement;
    HTMLBodyElement: typeof HTMLBodyElement;
  }

  interface HTMLElementTagNameMap {
    'srf-viz-app-servers': import('../components/AppServers.ts').AppServers;
    'srf-viz-attitude': import('../components/Attitude.ts').Attitude;
    'srf-viz-control-panel': import('../components/ControlPanel.ts').ControlPanel;
    'srf-viz-diagnostics': import('../components/Diagnostics.ts').Diagnostics;
    'srf-viz-panel-route': import('../components/PanelRoute.ts').PanelRoute;
    'srf-viz-time-chart': import('../components/TimeChart.ts').TimeChart;
    'srf-viz-topic-picker': import('../components/TopicPicker.ts').TopicPicker;
    'srf-viz-touch-pad': import('../components/TouchPad.ts').TouchPad;
  }

  namespace SrfViz {
    /** 화면에 적는 글: 그대로 적을 글 또는 t() 가 준 여러 언어의 글 (utils/i18n.ts) */
    type Said = import('../utils/i18n.ts').Said;
    /** 종류 번호 (net_protocol 의 Kind) → 메시지의 모양: SrfViz.Messages[4] = LaserScan */
    type Messages = import('../messages/index.ts').Messages;

    type Coordinates = Pick<import('../models/AppState.ts').AppState, 'frameTransform' | 'frameTransform3d' | 'robotPose'> & { lookup(target: string, source: string): import('../utils/geometry.ts').Transform | null }
      & Pick<typeof import('../utils/geometry.ts'), 'transformPoint' | 'yawOf'> & Pick<typeof import('../draw/mat4.ts'), 'mat4Apply'>;
    type RobotModel = import('../services/RobotModelService.ts').RobotModelService;
    interface Urdf {
      isArmLink: typeof import('../models/Urdf.ts').Urdf.isArmLink;
      armPoints: RobotModel['armPoints'];
      urdfJointAxes: RobotModel['jointAxes'];
      urdfLinkFrames: RobotModel['linkFrames'];
      urdfMeshItems: RobotModel['meshItems'];
      urdfPrimitives: RobotModel['primitives'];
      urdfTransforms: RobotModel['transforms'];
      urdfVisuals: RobotModel['visuals'];
    }

    /**
     * 뷰어가 플러그인을 만드는 함수 (default 의 이름마다 하나) 에 넣어 주는 것 가운데 플러그인들이 같이 쓰는 몫 (만드는 곳: plugin/HostPage.ts, 플러그인마다 다른 것은 plugin/PluginHost.ts).
     * 플러그인은 자기 토픽 · 서비스의 모양과 혼자 쓰는 것을 & 로 더한다. subscribe · callService 는 앞에 적은 모양부터 맞춰 보니 자기 것을 앞에 적는다:
     *   type AppsHost = { callService(name: 'apps/detail', request: { id: string }): Promise<AppDetail> } & SrfViz.Host;
     * 모양을 더하지 않은 토픽 · 서비스의 값은 unknown 이다.
     */
    interface Host extends Coordinates, Urdf {
      /** 이 화면의 창. 전역 window · document 대신 이것을 쓴다: host.window.document, host.window.setInterval, 요소는 define(host.window) */
      window: Window & typeof globalThis;
      /** 페이지 (SWC 의 App). 언어가 바뀌면 observeMessage('viz:lang-changed') 로 온다 */
      app: import('@dooboostore/simple-web-component').SwcAppInterface;
      // 화면에서 고른 것은 주소에: SWC 의 라우터
      router: import('@dooboostore/core-web').Router;
      // 데이터
      subscribe(name: string, callback: (message: unknown, origin: string) => void, options?: TopicOptions): () => void;
      registerTopic(topic: { name: string; kind?: number; qos?: string; source?: string; subscribe?: boolean; onDemand?: boolean }): Promise<unknown>;
      topicInfo(name: string): { subscribed?: boolean } | undefined;
      callService(name: string, request?: Record<string, unknown>, options?: CallOptions): Promise<unknown>;
      /** 액션의 목표를 기준 ★ 에게 (options.app 을 주면 그 App 에게). 답: 받아들였나. 끝은 답의 result 로, 진행은 options.feedback 으로 온다 */
      sendGoal<Result = unknown, Feedback = unknown>(name: string, goal?: object, options?: GoalOptions<Feedback>): Promise<Goal<Result>>;
      cancelGoal<Response = unknown>(name: string, request?: object, options?: { app?: string }): Promise<Response>;
      /** 대상 모두에게 */
      cancelGoalToTargets<Response = unknown>(name: string, request?: object): Promise<TargetReply<Response>[]>;
      /** 토픽의 마지막 값. 표시의 draw2d · draw3d 안에서는 지금 그리는 App 의 것 (frameTransform 들도) */
      latest(name: string): unknown;
      tfFrames(): string[];
      getParameters(node: string, names: string[]): Promise<{ values?: Record<string, unknown> }>;
      setParameters(node: string, parameters: Record<string, unknown>): Promise<{ results?: ParameterResult[] }>;
      /** 큰 메시지가 오는 중이면 '화면으로 40 %' */
      receivingText(topic: string, origin?: string): Said;
      /** payload = Writer 로 만든 바이트, kind = 종류 번호. 기준 ★ 에게. moves: 로봇을 움직이는 것 (멈춤보다 늦게 닿으면 버린다) */
      publish(topic: string, kind: number, payload: Iterable<number>, options?: { moves?: boolean }): boolean;
      /** 아직 이 브라우저를 떠나지 못한 바이트. Infinity = 연결이 없다 */
      bufferedAmount(): number;
      Writer: typeof import('../messages/index.ts').Writer;
      // 화면
      /** 오른쪽 자기 탭에 패널 하나. 맨 위 한 줄은 명령이 갈 곳 (components/PanelRoute.ts) */
      addPanel(title: Said, options?: PanelOptions): HTMLElement;
      addView(options: ViewOptions): View;
      view(id: string): View | null;
      toast(text: Said, ms?: number, ok?: boolean): void;
      // 2D · 3D 화면에 그리기. settings: 표시의 key → 켜짐
      addOverlay(overlay: Overlay): () => void;
      settings: Record<string, boolean>;
      drawingApp(): { origin: string; name: string; id: string } | null;
      /** 화면 오른쪽 아래 칸 ('3d' = 3D 화면에만) */
      addSceneControl(element: HTMLElement, mode?: '3d'): void;
      /** 지도 · 3D 화면을 누르고 끄는 도구. 돌려주는 것을 부르면 뗀다 */
      addMapTool(tool: MapTool): () => void;
      add3dTool(tool: Tool3d): () => void;
      draw: {
        grid2d(grid: string | Grid, canvasOf: (grid: Grid) => HTMLCanvasElement | null, alpha: number): void;
        grid3d(grid: string | Grid, canvasOf: (grid: Grid) => HTMLCanvasElement | null, alpha: number): void;
        arrow2d(origin: { x: number; y: number }, yaw: number, length: number, color: string, label: string): void;
        box3d(x: number, y: number, yaw: number, width: number, length: number, height: number, color: string): void;
        primitive3d(primitive: import('../services/RobotModelService.ts').RobotModelService.Primitive, base: import('../utils/geometry.ts').Flat): void;
        mesh3d(items: import('../draw/mesh3d.ts').Part[], base: import('../utils/geometry.ts').Flat, look?: { color?: number[]; alpha?: number }): void;
      };
      // 다른 플러그인 찾기. plugin: 아직 안 불렀거나 없으면 null · requirePlugin: 다 부른 뒤에 찾고, 없으면 화면에 알린다 (플러그인을 만드는 함수 안에서는 await 하지 않는다)
      plugin(name: string): Plugin | null;
      plugins(): Plugin[];
      requirePlugin(name: string, why?: string): Promise<Plugin | null>;
      // 붙은 App 들 · 기준 ★ 인 App ('' = 없음)
      apps(): App[];
      targets(): string[];
      appLabel(origin: string): string;
      reference(): string;
      setReference(origin: string): void;
      /** 기준 ★ 이 바뀌었다 (꼬리표): 옛 기준의 값을 버릴 때다. 그 뒤에 subscribe 가 새 기준의 마지막 값을 다시 준다 */
      references: import('@dooboostore/core').Observable<string>;
      /** 대상이나 기준이 바뀌었다 */
      targetChanges: import('@dooboostore/core').Observable<void>;
      /** 연결이 끊겨 모든 App 의 값이 비워졌다 */
      cleared: import('@dooboostore/core').Observable<void>;
      /** 대상 모두에게 같은 서비스 */
      callServiceToTargets<T = unknown>(name: string, request?: object, options?: { timeoutMs?: number }): Promise<TargetReply<T>[]>;
      /** 기준 ★ 에게만 가는 명령을 보낼 때: 대상이 여럿이면 그렇다고 알린다 */
      noteReferenceOnly(what: Said): void;
    }

    /** nav_msgs/OccupancyGrid 가운데 그리는 데 쓰는 것 */
    type Grid = Omit<Messages[8], 'header' | 'map_load_time'> & { header: { frame: string } };

    /** app: 받을 App "이름#id" (없으면 기준 ★) */
    type CallOptions = import('../services/CommandService.ts').CommandService.Options;
    type Goal<Result = unknown> = import('../services/ActionService.ts').ActionService.Goal<Result>;
    type GoalOptions<Feedback = unknown> = import('../services/ActionService.ts').ActionService.GoalOptions<Feedback>;

    interface ParameterResult { successful: boolean; reason?: string }
    /** 그 App 의 답, 못 받았으면 error */
    interface TargetReply<T> { origin: string; value?: T; error?: Error }

    /** cancel = 놓은 것이 아니다 (둘째 손가락 · 끊김 · 화면이 안 보이게 됨 · 창을 떠남): 아무것도 보내지 않는다 */
    interface MapTool {
      active(): boolean;
      down(world: { x: number; y: number }, event: PointerEvent): void;
      move(world: { x: number; y: number }, event: PointerEvent): void;
      up(world: { x: number; y: number }, event: PointerEvent): void;
      cancel(): void;
    }
    /** x · y = 화면의 자리 */
    interface Pointer3d {
      x: number;
      y: number;
      onPlane(z: number): { x: number; y: number } | null;
      heightAt(x: number, y: number): number | null;
    }
    interface Tool3d {
      active(): boolean;
      /** true 면 이 끌기를 가져간다 (아니면 화면 돌리기) */
      down(pointer: Pointer3d, event: PointerEvent): boolean;
      move(pointer: Pointer3d, event: PointerEvent): void;
      up(pointer: Pointer3d, event: PointerEvent): void;
      cancel(): void;
    }

    interface TopicOptions {
      allOrigins?: boolean;
      onDemand?: boolean;
      kind?: number;
      qos?: string;
    }

    /** 지도 위에 겹쳐 그리는 것. key · label · tool 만 주고 그리지 않으면 다른 표시가 읽는 켜고 끄기만 생긴다 (URDF 의 visual · collision) */
    interface Overlay {
      /** 켜고 끌 수 있다. host.settings 의 이름 */
      key?: string;
      /** 이것이 그리는 토픽: 켜면 꺼 둔 토픽도 받는다 */
      topics?: string[];
      label?: Said;
      /** 도구 줄의 켜고 끄는 단추 이름. visible: false 면 꼭 준다 (안 그러면 켤 곳이 없다) */
      tool?: Said;
      color?: string;
      /** 처음에 켜져 있나 (기본 true) */
      visible?: boolean;
      /** 그리는 차례, 작은 것 먼저 (기본 60). order3d: 3D 에서 (기본 order) */
      order?: number;
      order3d?: number;
      /** 지도 표시: 고른 지도 출처의 것만 */
      mapLayer?: boolean;
      /** App 마다가 아니라 한 번만 */
      once?: boolean;
      /** Fit 이 화면에 담을 네모 */
      bounds?(): { minX: number; minY: number; maxX: number; maxY: number } | null;
      draw2d?(context: CanvasRenderingContext2D, info: View2d): void;
      draw3d?(context: CanvasRenderingContext2D, info: View3d): void;
    }

    interface View2d {
      worldToScreen(x: number, y: number): { x: number; y: number };
      screenToWorld(x: number, y: number): { x: number; y: number };
      view: { scale: number; cx: number; cy: number };
      scale: number;
      width: number;
      height: number;
    }

    interface View3d extends Omit<import('../draw/points3d.ts').View3d, 'pointScale'> {
      project3d(x: number, y: number, z: number): { x: number; y: number; depth: number } | null;
      drawPoints(points: import('../draw/points3d.ts').Points): ReturnType<typeof import('../draw/points3d.ts').drawPoints>;
    }

    interface PanelOptions {
      /** reference (기본): 값도 단추도 기준 ★ 의 것 · targets: 명령이 대상 모두에게 */
      route?: 'reference' | 'targets';
      /** 그 줄 끝에 붙일 설명 */
      routeNote?: Said;
      /** 그 줄이 없다: 모든 App 을 함께 보이는 패널 */
      allApps?: boolean;
    }

    interface ViewOptions {
      id: string;
      title: Said;
      apps?: 'scene' | 'target' | 'none';
      closable?: boolean;
      open?: boolean;
      tools?: boolean | { key: string; label: Said }[];
      key?: string;
    }

    interface View {
      id: string;
      panel: HTMLElement;
      /** 보이게 되었다 (true) · 다른 탭으로 떠났거나 닫혔다 (false) */
      visibility: import('@dooboostore/core').Observable<boolean>;
      activate(): void;
      open(activate?: boolean): void;
      close(): void;
      setTitle(text: Said): void;
    }

    /**
     * 플러그인 하나가 내놓는 것. js 의 default 는 이름마다 이것을 만드는 함수다 (하나뿐이어도):
     *   export default { battery: (host: BatteryHost) => new BatteryPlugin(host) };
     * 차례: 그 함수 (페이지가 뜰 때 한 번) → 탭과 칸이 생긴다 → placed
     *   탭이 처음 보일 때 factory → connected, 떠날 때 disconnected, 다시 보일 때 connected (factory 는 한 번뿐)
     * 안 보여도 받아야 하는 것 (기록 · 2D · 3D 의 표시) 은 connected 가 아니라 만들 때 subscribe 로 듣는다.
     */
    interface PluginDefinition {
      /** 가운데 탭 */
      main?: PluginMain;
      /** 오른쪽 자기 탭의 칸. 여럿이면 차례로 */
      menu?: PluginMenu | PluginMenu[];
      /** 2D · 3D 화면에 겹쳐 그리는 것 */
      overlays?: Overlay[];
      /** 다른 플러그인이 쓸 것: host.plugin(이름).api */
      api?: unknown;
      /** main · menu 가 자리를 잡았다, 한 번 */
      placed?(): void;
    }
    /** 화면 하나. factory 가 준 엘리먼트를 그대로 놓는다 (본체는 태그 이름을 모른다). 글은 div 의 innerHTML 이 되고, connected 는 그 div 를 받는다 */
    interface PluginScreen<Element extends HTMLElement = HTMLElement> {
      title: Said;
      factory: string | HTMLElement | ((host: Host) => string | HTMLElement);
      connected?(host: Host, element: Element): void;
      disconnected?(host: Host, element: Element): void;
    }
    /** id 가 없으면 플러그인의 이름 */
    interface PluginMain<Element extends HTMLElement = HTMLElement> extends PluginScreen<Element>, Omit<ViewOptions, 'id' | 'title'> { id?: string }
    interface PluginMenu<Element extends HTMLElement = HTMLElement> extends PluginScreen<Element>, PanelOptions {}

    /** 뷰어에 불러온 플러그인: api = 다른 플러그인이 쓰라고 준 것, panel · tab = 오른쪽 패널 (없으면 null) */
    interface Plugin {
      name: string;
      title: Said;
      module: unknown;
      api: unknown;
      panel: HTMLElement | null;
      tab: HTMLElement | null;
      activate(): void;
    }

    /** 붙어 있는 App. origin = 꼬리표 "이름#id" */
    interface App {
      origin: string;
      name: string;
      id: string;
      visible: boolean;
      label: string;
    }
  }
}

export {};
