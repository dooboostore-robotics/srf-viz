// 붙은 App 하나 (꼬리표 "이름#id"). 이름이 같아도 id 가 다르면 다른 App 이다. 마지막 값 · tf · 표시 켜고 끄기 · 토픽 통계를 따로 든다
import type { Link } from '../utils/state.ts';

const LIVE_MS = 5000;

/** 한 토픽이 이 App 에서 온 수 */
interface TopicCount { count: number; countAtTick: number; hz: number }

export class App {
  readonly name: string;
  readonly id: string;
  readonly latest = new Map<string, unknown>();
  readonly tf = new Map<string, Link>();
  readonly stats = new Map<string, TopicCount>();
  /** 이 App 에서만 끈 표시: 표시 이름 → 켜짐 */
  readonly settings: Record<string, boolean>;
  visible: boolean;
  /** 마지막으로 온 때 (performance.now) */
  at = 0;
  /** App 정보 (app/info) 를 물은 때 */
  asked = -Infinity;
  /** 내는 토픽 (App 정보가 온 뒤) */
  publishes?: Set<string>;
  /** 받는 것 (구독 · 서비스) 이 없다: 중계만 하는 App */
  silent = false;

  /** off: 끈 표시들, '*' = 이 App 을 안 그린다 */
  constructor(readonly origin: string, off: string[]) {
    this.name = App.nameOf(origin);
    this.id = App.idOf(origin);
    this.settings = Object.fromEntries(off.map((key) => [key, false]));
    this.visible = !off.includes('*');
  }

  static nameOf(origin: string) { return origin.replace(/#[0-9a-f]+$/, ''); }
  static idOf(origin: string) { return origin.match(/#([0-9a-f]+)$/)?.[1] ?? ''; }

  live() { return performance.now() - this.at < LIVE_MS; }

  /** 끈 것들: 생성자가 받는 그대로 */
  off() { return [...(this.visible ? [] : ['*']), ...Object.keys(this.settings).filter((key) => this.settings[key] === false)]; }

  receive(topic: string, value: unknown) {
    this.latest.set(topic, value);
    this.at = performance.now();
    let stats = this.stats.get(topic);
    if (!stats) this.stats.set(topic, (stats = { count: 0, countAtTick: 0, hz: 0 }));
    stats.count += 1;
  }

  /** elapsed: 지난번부터 몇 초 */
  countHz(elapsed: number) {
    for (const stats of this.stats.values()) {
      stats.hz = (stats.count - stats.countAtTick) / elapsed;
      stats.countAtTick = stats.count;
    }
  }
}
