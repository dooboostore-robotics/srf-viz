// 게이트웨이 (이 화면을 준 서버) 와의 연결 하나: 붙고, 끊기면 다시 붙고, 보내고, 온 것을 알린다. 무엇이 오가는지는 모른다 (토픽 · 서비스 · 액션의 일)
import { Sim } from '@dooboostore/simple-boot';
import type { ConstructorType } from '@dooboostore/core';
import { Listeners } from '../utils/Listeners.ts';
import { MessageParts, type Arriving } from '../utils/MessageParts.ts';
import { decodeFrame } from '../utils/messages.ts';

const OUTBOX = 100;  // 연결 중에 모아 두는 수

export namespace GatewayRepository {
  export const SYMBOL = Symbol.for('GatewayRepository');
  export type Data = string | Uint8Array<ArrayBuffer>;
  /** 바이트로 온 메시지 하나 */
  export type Frame = ReturnType<typeof decodeFrame>;
  /** 글로 온 것 (JSON) */
  export interface Text { id?: number; event?: string; type?: string }
}

export interface GatewayRepository {
  /** 한 번 부른다: 끊기면 1 초마다 다시 붙는다 */
  connect(): void;
  isOpen(): boolean;
  /** 아직 이 브라우저를 떠나지 못한 바이트. Infinity = 연결이 없다 */
  sending(): number;
  /** 아직 연결 중이면 모아 뒀다가 열리면 보낸다 (새로고침 직후의 첫 클릭). false = 못 보냈다 */
  send(data: GatewayRepository.Data): boolean;
  /** 모아 둔 것을 도로 뺀다: 실패했다고 한 명령이 붙은 뒤에 나가면 안 된다 */
  withdraw(data: GatewayRepository.Data): void;
  /** 조각으로 오는 중인 큰 메시지 */
  arriving(): Arriving | null;
  dropArriving(topic: string): void;
  onOpen(listener: () => void): () => void;
  onClose(listener: () => void): () => void;
  onFrame(listener: (frame: GatewayRepository.Frame) => void): () => void;
  onText(listener: (message: GatewayRepository.Text) => void): () => void;
  /** 이 토픽의 큰 메시지가 한 조각 더 왔다 */
  onArriving(listener: (topic: string) => void): () => void;
}

export default (container: symbol): ConstructorType<GatewayRepository> => {
  @Sim({ symbol: GatewayRepository.SYMBOL, container })
  class GatewayRepositoryImpl implements GatewayRepository {
    private socket: WebSocket | null = null;
    private outbox: GatewayRepository.Data[] = [];
    private readonly parts = new MessageParts();
    private readonly opened = new Listeners<[]>();
    private readonly closed = new Listeners<[]>();
    private readonly frames = new Listeners<[GatewayRepository.Frame]>();
    private readonly texts = new Listeners<[GatewayRepository.Text]>();
    private readonly arrivals = new Listeners<[string]>();

    onOpen(listener: () => void) { return this.opened.add(listener); }
    onClose(listener: () => void) { return this.closed.add(listener); }
    onFrame(listener: (frame: GatewayRepository.Frame) => void) { return this.frames.add(listener); }
    onText(listener: (message: GatewayRepository.Text) => void) { return this.texts.add(listener); }
    onArriving(listener: (topic: string) => void) { return this.arrivals.add(listener); }

    isOpen() { return this.socket?.readyState === WebSocket.OPEN; }
    sending() { return this.isOpen() ? this.socket!.bufferedAmount : Infinity; }
    arriving() { return this.parts.arriving(); }
    dropArriving(topic: string) { this.parts.drop(topic); }

    send(data: GatewayRepository.Data) {
      if (this.isOpen()) this.socket!.send(data);
      else if (this.socket?.readyState === WebSocket.CONNECTING) this.outbox = [...this.outbox, data].slice(-OUTBOX);
      else return false;
      return true;
    }
    withdraw(data: GatewayRepository.Data) { this.outbox = this.outbox.filter((one) => one !== data); }

    connect() {
      const now = this.socket = new WebSocket(`${location.protocol === 'https:' ? 'wss' : 'ws'}://${location.host}/ws?parts=1`);
      now.binaryType = 'arraybuffer';
      now.onopen = () => {
        this.opened.tell();
        for (const data of this.outbox.splice(0)) now.send(data);
      };
      now.onclose = () => {
        this.outbox = [];  // 끊기기 전에 낸 주행 명령이 다시 붙은 뒤 옛 속도로 나가면 안 된다
        this.parts.clear();
        this.closed.tell();
        this.askForThePin();
        setTimeout(() => this.connect(), 1000);
      };
      now.onerror = () => now.close();
      now.onmessage = ({ data }) => (typeof data === 'string' ? this.takeText(data) : this.takeBytes(data));
    }

    /** viz 를 다시 켜면 세션이 끝난다 → PIN 화면으로 */
    private askForThePin() {
      fetch('/builtin_views.json', { cache: 'no-store' }).then((response) => { if (response.status === 401) location.reload(); }).catch(() => {});
    }

    private takeText(data: string) {
      let message: GatewayRepository.Text;
      try { message = JSON.parse(data); } catch (error) { console.error(error); return; }
      this.texts.tell(message);
    }

    private takeBytes(buffer: ArrayBuffer) {
      const whole = MessageParts.isPart(buffer) ? this.join(buffer) : buffer;
      if (!whole) return;
      let frame: GatewayRepository.Frame;
      try { frame = decodeFrame(whole); } catch (error) { console.error('frame decode', error); return; }
      if (frame.type === 1) this.parts.drop(frame.topic, frame.origin);  // 보내던 것을 버리고 새 것을 통째로 보냈다
      this.frames.tell(frame);
    }

    private join(buffer: ArrayBuffer) {
      const before = this.parts.arriving(), whole = this.parts.join(buffer), topic = (this.parts.arriving() ?? before)?.topic;  // 다 온 것도 알린다
      if (topic !== undefined) this.arrivals.tell(topic);
      return whole;
    }
  }
  return GatewayRepositoryImpl;
};
