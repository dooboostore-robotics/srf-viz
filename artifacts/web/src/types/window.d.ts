/**
 * Global types of the web viewer
 */
declare global {
  interface Window {
    HTMLElement: typeof HTMLElement;
    HTMLBodyElement: typeof HTMLBodyElement;
  }

  interface WindowEventMap {
    /** 기준 ★ 이 바뀌었다 (detail = 꼬리표) */
    'app-reference': CustomEvent<string>;
    /** 대상이 바뀌었다 */
    'app-targets': CustomEvent;
  }

  interface HTMLElementTagNameMap {
    'srf-attitude': import('../components/Attitude.ts').Attitude;
    'srf-diagnostics': import('../components/Diagnostics.ts').Diagnostics;
    'srf-display-list': import('../components/DisplayList.ts').DisplayList;
    'srf-time-chart': import('../components/TimeChart.ts').TimeChart;
    'srf-toast': import('../components/Toast.ts').Toast;
    'srf-topic-list': import('../components/TopicList.ts').TopicList;
    'srf-topic-picker': import('../components/TopicPicker.ts').TopicPicker;
    'srf-topic-window': import('../components/TopicWindow.ts').TopicWindow;
    'srf-view-tabs': import('../components/ViewTabs.ts').ViewTabs;
    'srf-view-tools': import('../components/ViewTools.ts').ViewTools;
  }

  namespace SrfViz {
    /** 화면에 적는 글: 그대로 적을 글 또는 t() 가 준 여러 언어의 글 (utils/i18n.ts) */
    type Said = import('../utils/i18n.ts').Said;

    /**
     * 뷰어가 플러그인의 init(host) 에 넣어 주는 것 가운데 플러그인들이 같이 쓰는 몫 (만드는 곳: utils/viewer.js 의 host).
     * 플러그인은 자기 토픽 · rpc 의 모양과 혼자 쓰는 것을 & 로 더한다. onTopic · rpc 는 앞에 적은 모양부터 맞춰 보니 자기 것을 앞에 적는다:
     *   type AppsHost = { rpc(method: 'apps/detail', params: { id: string }): Promise<AppDetail> } & SrfViz.Host;
     * 모양을 더하지 않은 토픽 · rpc 의 값은 unknown 이다.
     */
    interface Host {
      /** 페이지 (SWC 의 App). 언어가 바뀌면 observeMessage('viz:lang-changed') 로 온다 */
      app: import('@dooboostore/simple-web-component').SwcAppInterface;
      // 화면에서 고른 것은 주소에: SWC 의 라우터
      router: import('@dooboostore/core-web').Router;
      // 데이터
      onTopic(name: string, callback: (message: unknown, origin: string) => void, options?: TopicOptions): () => void;
      registerTopic(topic: { name: string; kind?: number; qos?: string; source?: string; subscribe?: boolean; onDemand?: boolean }): Promise<unknown>;
      topicInfo(name: string): { subscribed?: boolean } | undefined;
      rpc(method: string, params?: Record<string, unknown>, timeoutMs?: number): Promise<unknown>;
      // 화면
      addPanel(title: Said, options?: PanelOptions): HTMLElement;
      addView(options: ViewOptions): View;
      view(id: string): View | null;
      toast(text: Said, ms?: number, ok?: boolean): void;
      // 다른 플러그인 찾기. plugin: 아직 안 불렀거나 없으면 null · requirePlugin: 다 부른 뒤에 찾고, 없으면 화면에 알린다 (init 안에서는 await 하지 않는다)
      plugin(name: string): Plugin | null;
      plugins(): Plugin[];
      requirePlugin(name: string, why?: string): Promise<Plugin | null>;
      // 붙은 App 들 · 기준 ★ 인 App ('' = 없음)
      apps(): App[];
      appLabel(origin: string): string;
      reference(): string;
      setReference(origin: string): void;
    }

    interface TopicOptions {
      allOrigins?: boolean;
      onDemand?: boolean;
      kind?: number;
      qos?: string;
    }

    interface PanelOptions {
      route?: 'reference' | 'targets';
      routeNote?: Said;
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
      activate(): void;
      open(activate?: boolean): void;
      close(): void;
      setTitle(text: Said): void;
    }

    /** 뷰어에 불러온 플러그인: api = 그 init 이 돌려준 값, panel · tab = 오른쪽 패널 (없으면 null) */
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
