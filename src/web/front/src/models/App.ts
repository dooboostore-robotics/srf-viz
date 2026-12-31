// 붙은 App 하나 (꼬리표 "이름#id"). 이름이 같아도 id 가 다르면 다른 App 이다. 보내 온 것 · 표시 켜고 끄기를 따로 든다
import { AppState } from './AppState.ts';

const LIVE_MS = 5000;

export class App {
  readonly name: string;
  readonly id: string;
  readonly state = new AppState();
  /** 이 App 에서만 끈 표시: 표시 이름 → 켜짐 */
  readonly settings: Record<string, boolean>;
  visible: boolean;
  /** 마지막으로 온 때 (performance.now) */
  at = 0;
  /** 왕복 시간 (ms). undefined = 모른다 */
  rtt?: number;
  /** App 정보 (app/info) 를 물은 때 */
  asked = -Infinity;
  /** 내는 토픽 (App 정보가 온 뒤) */
  publishes?: Set<string>;
  /** 받는 것 (구독 · 서비스) 의 수 (App 정보가 온 뒤) */
  receives?: number;

  /** off: 끈 표시들, '*' = 이 App 을 안 그린다 */
  constructor(readonly origin: string, off: string[]) {
    this.name = App.nameOf(origin);
    this.id = App.idOf(origin);
    this.settings = Object.fromEntries(off.map((key) => [key, false]));
    this.visible = !off.includes('*');
  }

  static nameOf(origin: string) { return origin.replace(/#[0-9a-f]+$/, ''); }
  static idOf(origin: string) { return origin.match(/#([0-9a-f]+)$/)?.[1] ?? ''; }

  /** 받는 것이 없다: 중계만 하는 App, 또는 켜지거나 꺼지는 중인 로봇 */
  get silent() { return this.receives === 0; }

  live() { return performance.now() - this.at < LIVE_MS; }

  /** 끈 것들: 생성자가 받는 그대로 */
  off() { return [...(this.visible ? [] : ['*']), ...Object.keys(this.settings).filter((key) => this.settings[key] === false)]; }

  receive(topic: string, kind: number, value: unknown) {
    this.state.receive(topic, kind, value);
    this.at = performance.now();
  }
}
