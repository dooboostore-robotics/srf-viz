type Status = SrfViz.Messages[10]['status'][number];
type DeviceHost = { subscribe(name: 'diagnostics', callback: (message: SrfViz.Messages[10]) => void): () => void } & SrfViz.Host;

const FRESH_MS = 3000;

/**
 * 장치 하나가 diagnostics 로 알리는 상태 (name = 그 상태의 이름). 끊기면 없는 것으로 보고, 기준 ★ 이 바뀌면 앞 App 의 것을 잊는다.
 * heard = 올 때마다 (stamp: 그 메시지의 시각)
 */
export class DeviceStatus {
  private last: Status | null = null;
  private at = 0;

  constructor(host: DeviceHost, private readonly name: string, heard: (status: Status, stamp: number) => void = () => {}) {
    let made = false;
    host.subscribe('diagnostics', ({ header, status }) => {
      for (const one of status || []) {
        if (one.name !== this.name) continue;
        this.last = one;
        this.at = performance.now();
        if (made) heard(one, header.stamp); else queueMicrotask(() => heard(one, header.stamp));  // what is there already comes inside subscribe: whoever makes this has no `status` to ask yet
      }
    });
    host.references.subscribe(() => { this.last = null; });
    made = true;
  }

  /** null: 한동안 안 온다 */
  get now() { return this.last && performance.now() - this.at <= FRESH_MS ? this.last : null; }
  /** 마지막 상태의 값 하나, 없으면 '-' */
  value(key: string) { return this.last?.values?.find((entry) => entry.key === key)?.value ?? '-'; }
}
