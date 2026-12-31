// 조각으로 오는 큰 메시지를 하나로 붙인다. 작은 토픽이 조각 사이에 온다 (형식: srf_viz/web/websocket.hpp)
import { Reader } from './messages.ts';

const PART = 100;  // 조각의 첫 바이트

/** 오는 중인 큰 메시지. part: 온 몫 (0 – 1) */
export interface Arriving { topic: string; origin: string; part: number }

export class MessageParts {
  private joining: { number: number; topic: string; origin: string; body: Uint8Array<ArrayBuffer>; got: number } | null = null;

  static isPart(buffer: ArrayBuffer) { return new Uint8Array(buffer, 0, 1)[0] === PART; }

  /** 다 모이면 메시지를, 아니면 null */
  join(buffer: ArrayBuffer): ArrayBuffer | null {
    const head = new DataView(buffer), number = head.getUint32(1, true), offset = head.getUint32(5, true), total = head.getUint32(9, true), bytes = new Uint8Array(buffer, 13);
    if (offset === 0) {
      const reader = new Reader(buffer.slice(13));
      reader.u8();
      const [topic, origin = ''] = reader.str().split('\0');
      this.joining = { number, topic, origin, body: new Uint8Array(total), got: 0 };
    }
    const joining = this.joining;
    if (joining?.number !== number || joining.got !== offset) return null;  // 그만 듣기로 한 것의 남은 조각
    joining.body.set(bytes, offset);
    joining.got += bytes.length;
    if (joining.got < total) return null;
    this.joining = null;
    return joining.body.buffer;
  }

  arriving(): Arriving | null {
    return this.joining && { topic: this.joining.topic, origin: this.joining.origin, part: this.joining.got / this.joining.body.length };
  }

  /** 모으던 것이 이 토픽의 것이면 버린다. origin 을 주면 그 App 의 것일 때만 */
  drop(topic: string, origin?: string) {
    if (this.joining?.topic === topic && (origin === undefined || !this.joining.origin || this.joining.origin === origin)) this.joining = null;
  }

  clear() { this.joining = null; }
}
