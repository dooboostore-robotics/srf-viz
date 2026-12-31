// 게이트웨이와의 소켓 하나. 셋 (토픽 · 서비스 · 액션) 이 같은 page 로 한 화면이 된다 (서버의 web/channel)
import { MessageParts } from '../messages/index.ts';

export type Line = 'topic' | 'service' | 'action';

export class GatewaySocket {
  /** 지금까지 보낸 수: 부를 때 셋의 것을 적으면 서버가 그 차례를 지킨다 */
  sent = 0;
  readonly parts = new MessageParts();
  private readonly socket: WebSocket;

  constructor(line: Line, page: string, on: { opened(): void; closed(): void; message(data: string | ArrayBuffer, parts: MessageParts): void }) {
    const now = this.socket = new WebSocket(`${location.protocol === 'https:' ? 'wss' : 'ws'}://${location.host}/ws/${line}?page=${page}`);
    now.binaryType = 'arraybuffer';
    now.onopen = () => on.opened();
    now.onclose = () => on.closed();
    now.onerror = () => now.close();
    now.onmessage = ({ data }) => on.message(data, this.parts);
  }

  isOpen() { return this.socket.readyState === WebSocket.OPEN; }
  bufferedAmount() { return this.socket.bufferedAmount; }
  send(data: string | Uint8Array<ArrayBuffer>) {
    this.socket.send(data);
    this.sent += 1;
  }
  close() {
    this.socket.onopen = this.socket.onclose = this.socket.onmessage = null;  // 이미 떠난 화면의 것은 듣지 않는다
    this.socket.close();
  }
}
