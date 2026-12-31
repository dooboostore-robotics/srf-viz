import { originOf, type AppId, type AppInfo } from './AppInfo.ts';

const HISTORY = 30;  // 연결마다 기록 (2 초 × 30 = 1 분)

export interface HeardApp { info: AppInfo; at: number }
export interface LinkRecord { rtt: number; tx: number; rx: number; dropped: number }

/** srf/apps 로 들은 App 들과 연결마다의 기록. 안 들리는 App 은 멈춘 채 남았다가 FORGET_MS 에 사라진다 */
export class AppsModel {
  static readonly STALE_MS = 5000;    // 이만큼 안 들리면 끊김
  static readonly FORGET_MS = 60000;  // 이만큼 안 들리면 목록에서 뺀다
  readonly apps = new Map<string, HeardApp>();  // id → { info, at }
  private readonly records = new Map<string, LinkRecord[]>();  // "자식|부모" (붙인 쪽 | 받은 쪽)

  hear(info: AppInfo) {
    this.apps.set(info.id, { info, at: Date.now() });
    for (const link of info.links || []) {
      if (link.dir !== 'out') continue;  // 연결마다 붙인 쪽 기록 하나만
      const key = `${info.id}|${link.id}`, list = this.records.get(key) || [];
      list.push({ rtt: link.rtt_ms, tx: link.tx_rate, rx: link.rx_rate, dropped: link.dropped });
      if (list.length > HISTORY) list.shift();
      this.records.set(key, list);
    }
  }

  /** 그 연결의 최근 1 분. 받은 쪽 카드도 같은 연결의 추이를 보여 준다 */
  recordsOf(id: string, link: { dir: 'in' | 'out'; id: string }) { return this.records.get(link.dir === 'out' ? `${id}|${link.id}` : `${link.id}|${id}`) ?? []; }

  isLive({ at }: HeardApp) { return Date.now() - at <= AppsModel.STALE_MS; }
  /** 이름이 name 인 App 이 지금 들리나 */
  isHeard(name: string) { return [...this.apps.values()].some((app) => app.info.app === name && this.isLive(app)); }
  silent() { return [...this.apps.values()].filter((app) => !this.isLive(app)).length; }

  /** 잊는다: 오래 안 들림 · 또는 다시 켠 App 의 옛 id (같은 이름이 새 id 로 들린다 — core::AppsModel 과 같은 규칙) */
  forget() {
    for (const [id, app] of this.apps) {
      if (Date.now() - app.at > AppsModel.FORGET_MS || (!this.isLive(app) && this.isHeard(app.info.app))) this.apps.delete(id);
    }
  }

  /** 꼬리표마다 그 App 의 연결 중 가장 짧은 왕복 (보통 이 viz 로의 연결 하나) */
  shortestTrips(isKnown: (app: AppId) => boolean) {
    return new Map([...this.apps.values()].filter(({ info }) => isKnown(info)).map(({ info }) => {
      const trips = (info.links || []).map((link) => link.rtt_ms).filter((value) => value >= 0);
      return [originOf(info), { rtt_ms: trips.length ? Math.min(...trips) : undefined }];
    }));
  }
}
