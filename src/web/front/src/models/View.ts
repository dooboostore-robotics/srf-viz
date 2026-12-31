import { Subject } from '@dooboostore/core';
import type { ViewService } from '../services/ViewService.ts';
import type { Said } from '../utils/i18n.ts';

export namespace View {
  /** 이 화면이 그리는 장면: 2D · 3D */
  export type Scene = 'map' | '3d';
  export interface Options extends SrfViz.ViewOptions { scene?: Scene }
}

/** 가운데 화면 하나. 플러그인은 addView 가 준 이것으로 열고 닫는다 */
export class View implements SrfViz.View {
  readonly id: string;
  /** 열림 · 닫힘을 주소에 적는 이름 */
  readonly key: string;
  title: Said;
  closed = false;
  readonly apps?: SrfViz.ViewOptions['apps'];
  readonly closable: boolean;
  readonly standardOpen: boolean;
  readonly tools: NonNullable<SrfViz.ViewOptions['tools']>;
  readonly scene?: View.Scene;
  /** 더하자마자 있다: ViewPanels 가 둔 자리 · ViewTabs 가 둔 탭 */
  panel!: HTMLElement;
  tab!: HTMLElement;
  readonly visibility = new Subject<boolean>();
  private shown = false;

  constructor({ id, title, apps, closable = true, open = true, tools = id === 'moveit', key = id, scene }: View.Options, private readonly views: ViewService) {
    this.id = id;
    this.key = key;
    this.title = title || id;
    this.apps = apps;
    this.closable = closable;
    this.standardOpen = open;
    this.tools = tools;
    this.scene = scene;
  }

  /** App 들을 겹쳐 그리는 화면: App 표가 뜬다 */
  get drawsApps() { return (this.apps ?? (this.scene && 'scene')) === 'scene'; }

  activate() { this.views.activate(this.id); }
  open(activate = true) { this.views.open(this.id, activate); }
  close() { this.views.close(this.id); }
  setTitle(text: Said) { this.views.rename(this.id, text); }

  /** 보이게 되었다 · 떠났다 */
  show(on: boolean) {
    if (on === this.shown) return;
    this.shown = on;
    this.visibility.next(on);
  }
}
