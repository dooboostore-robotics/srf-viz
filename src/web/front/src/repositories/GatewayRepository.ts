// 게이트웨이 (이 화면을 준 서버) 와의 연결: 소켓 셋 (토픽 · 서비스 · 액션) 이 함께 붙고, 하나라도 끊기면 셋 다 다시 붙는다. 보내고, 온 것을 알린다. 무엇이 오가는지는 모른다 (토픽 · 서비스 · 액션의 일)
import { Sim } from '@dooboostore/simple-boot';
import { Subject, type ConstructorType, type Observable } from '@dooboostore/core';
import { decodeFrame, MessageParts, type Arriving } from '../messages/index.ts';
import { GatewaySocket, type Line } from './GatewaySocket.ts';

const OUTBOX = 100;  // 연결 중에 모아 두는 수

export namespace GatewayRepository {
  export const SYMBOL = Symbol.for('GatewayRepository');
  /** 부르기는 객체로: 나갈 때 셋이 그때까지 보낸 수 (sent) 를 붙인다 */
  export type Data = string | Uint8Array<ArrayBuffer> | object;
  /** 바이트로 온 메시지 하나 */
  export type Frame = ReturnType<typeof decodeFrame>;
  /** 글로 온 것 (JSON) */
  export interface Text { id?: number; type?: string }
}

export interface GatewayRepository {
  /** 한 번 부른다: 끊기면 1 초마다 다시 붙는다 */
  connect(): void;
  /** 셋 다 붙어 있다 */
  isOpen(): boolean;
  /** 토픽 가운데 아직 이 브라우저를 떠나지 못한 바이트. Infinity = 연결이 없다 */
  bufferedAmount(): number;
  /** 아직 연결 중이면 모아 뒀다가 열리면 보낸다 (새로고침 직후의 첫 클릭). false = 못 보냈다 */
  send(data: GatewayRepository.Data, line?: Line): boolean;
  /** 모아 둔 것을 도로 뺀다: 실패했다고 한 명령이 붙은 뒤에 나가면 안 된다 */
  withdraw(data: GatewayRepository.Data): void;
  /** 조각으로 오는 중인 큰 메시지 */
  arriving(): Arriving | null;
  dropArriving(topic: string): void;
  readonly opened: Observable<void>;
  readonly closed: Observable<void>;
  readonly frames: Observable<GatewayRepository.Frame>;
  readonly texts: Observable<GatewayRepository.Text>;
  /** 이 토픽의 큰 메시지가 한 조각 더 왔다 */
  readonly arrivals: Observable<string>;
}

export default (container: symbol): ConstructorType<GatewayRepository> => {
  @Sim({ symbol: GatewayRepository.SYMBOL, container })
  class GatewayRepositoryImpl implements GatewayRepository {
    private readonly sockets = new Map<Line, GatewaySocket>();
    private connecting = false;
    private outbox: { data: GatewayRepository.Data; line: Line }[] = [];
    readonly opened = new Subject<void>();
    readonly closed = new Subject<void>();
    readonly frames = new Subject<GatewayRepository.Frame>();
    readonly texts = new Subject<GatewayRepository.Text>();
    readonly arrivals = new Subject<string>();

    isOpen() { return this.sockets.size === 3 && [...this.sockets.values()].every((socket) => socket.isOpen()); }
    bufferedAmount() { return this.isOpen() ? this.sockets.get('topic')!.bufferedAmount() : Infinity; }
    arriving() { return [...this.sockets.values()].map(({ parts }) => parts.arriving()).find(Boolean) ?? null; }
    dropArriving(topic: string) { for (const { parts } of this.sockets.values()) parts.drop(topic); }

    send(data: GatewayRepository.Data, line: Line = 'topic') {
      if (this.isOpen()) this.sendNow(data, line);
      else if (this.connecting) this.outbox = [...this.outbox, { data, line }].slice(-OUTBOX);
      else return false;
      return true;
    }
    withdraw(data: GatewayRepository.Data) { this.outbox = this.outbox.filter((one) => one.data !== data); }

    // 토픽은 마지막에: 붙자마자 온 것의 답을 부를 수 있게
    connect() {
      const page = Array.from(crypto.getRandomValues(new Uint8Array(16)), (byte) => byte.toString(16).padStart(2, '0')).join('');
      const open = (line: Line, opened: () => void) => this.sockets.set(line, new GatewaySocket(line, page, { opened, closed: () => this.lost(), message: (data, parts) => (typeof data === 'string' ? this.takeText(data) : this.takeBytes(data, parts)) }));
      const both = () => { if ([...this.sockets.values()].every((socket) => socket.isOpen())) open('topic', () => this.ready()); };
      this.connecting = true;
      open('service', both);
      open('action', both);
    }

    private ready() {
      this.connecting = false;
      this.opened.next();
      for (const { data, line } of this.outbox.splice(0)) this.sendNow(data, line);
    }

    private lost() {
      this.connecting = false;
      this.outbox = [];  // 끊기기 전에 낸 주행 명령이 다시 붙은 뒤 옛 속도로 나가면 안 된다
      for (const socket of this.sockets.values()) socket.close();
      this.sockets.clear();
      this.closed.next();
      this.askForThePin();
      setTimeout(() => this.connect(), 1000);
    }

    private sendNow(data: GatewayRepository.Data, line: Line) {
      const plain = typeof data === 'string' || data instanceof Uint8Array;
      this.sockets.get(line)!.send(plain ? data : JSON.stringify({ ...data, sent: (['topic', 'service', 'action'] as const).map((one) => this.sockets.get(one)!.sent) }));
    }

    /** viz 를 다시 켜면 세션이 끝난다 → PIN 화면으로 */
    private askForThePin() {
      fetch('/builtin_views.json', { cache: 'no-store' }).then((response) => { if (response.status === 401) location.reload(); }).catch(() => {});
    }

    private takeText(data: string) {
      let message: GatewayRepository.Text;
      try { message = JSON.parse(data); } catch (error) { console.error(error); return; }
      this.texts.next(message);
    }

    private takeBytes(buffer: ArrayBuffer, parts: MessageParts) {
      const whole = MessageParts.isPart(buffer) ? this.join(buffer, parts) : buffer;
      if (!whole) return;
      let frame: GatewayRepository.Frame;
      try { frame = decodeFrame(whole); } catch (error) { console.error('frame decode', error); return; }
      if (frame.type === 1) parts.drop(frame.topic, frame.origin);  // 보내던 것을 버리고 새 것을 통째로 보냈다
      this.frames.next(frame);
    }

    private join(buffer: ArrayBuffer, parts: MessageParts) {
      const before = parts.arriving(), whole = parts.join(buffer), topic = (parts.arriving() ?? before)?.topic;  // 다 온 것도 알린다
      if (topic !== undefined) this.arrivals.next(topic);
      return whole;
    }
  }
  return GatewayRepositoryImpl;
};
