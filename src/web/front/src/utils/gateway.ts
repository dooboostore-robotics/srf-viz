// 게이트웨이 (이 화면을 준 서버) 와의 연결 하나: 보내기, rpc, 이벤트, 조각으로 오는 큰 메시지, 끊기면 다시 붙기
import { decodeFrame, Reader, RPC_MESSAGE, Writer } from './messages.ts';

type Frame = ReturnType<typeof decodeFrame>;
type Reply = Record<string, any>;  // 답 · 이벤트의 모양은 부르는 쪽이 안다
interface Pending { resolve(value: any): void; reject(error: Error): void; timer: number }
/** 게이트웨이가 글로 보내는 것 */
interface TextMessage {
  id?: number; ok?: boolean; result?: Reply; error?: string;                       // rpc 의 답
  event?: string; params?: Reply;                                                  // 이벤트
  type?: 'incoming' | 'changed' | 'robot'; items?: Incoming[]; topic?: string; origin?: string; connected?: boolean;
}
/** 로봇 → 게이트웨이에서 오는 중인 큰 메시지. part: 온 몫 (0 – 1) */
interface Incoming { topic: string; origin: string; part: number }

/** 화면이 듣는 것 */
export interface GatewayListener {
  open(): void;
  close(): void;
  frame(frame: Frame): void;
  /** 로봇이 붙었다 · 떨어졌다 */
  app(connected: boolean): void;
  /** 듣지 않는 사이 바뀌었거나 보내다 그만두었다: 들고 있던 값은 옛 것이다 */
  changed(topic: string, origin: string): void;
  /** 이 토픽의 큰 메시지가 얼마나 왔나 (receiving) 가 바뀌었다 */
  progress(topic: string): void;
}

const PART = 100;      // 조각으로 온 큰 메시지 (형식: srf_viz/web/websocket.hpp)
const OUTBOX = 100;    // 연결 중에 모아 두는 수

let listener: GatewayListener;
let socket: WebSocket | null = null;
let self = '';         // 이 viz 자신의 App 꼬리표 "이름#id" (viz/self)
let appWasAway = false;
let sequence = 0;
let outbox: { data: string | Uint8Array<ArrayBuffer>; id?: number }[] = [];
let joining: { number: number; topic: string; origin: string; body: Uint8Array<ArrayBuffer>; got: number } | null = null;  // 모으는 중인 것
let incoming: Incoming[] = [];
const pendings = new Map<number, Pending>();
const eventHandlers = new Map<string, Set<(params: Reply) => void>>();
const onDemand = new Map<string, number>();  // 고른 동안만 듣는 토픽 (수십 MB 인 latched) → 듣는 부품 수

export const isOpen = () => socket?.readyState === WebSocket.OPEN;
/** 아직 이 브라우저를 떠나지 못한 바이트. Infinity = 연결이 없다 */
export const sending = () => isOpen() ? socket!.bufferedAmount : Infinity;
/** 이 viz 자신의 꼬리표. viz 가 낸 것 (출처 없는 메시지) 도 이 App 의 것으로 본다 */
export const selfOrigin = () => self;

/** 새로고침 직후처럼 아직 연결 중이면 모아뒀다가 열리면 보낸다 (첫 클릭 유실 방지). false = 못 보냈다 */
function send(data: string | Uint8Array<ArrayBuffer>, id?: number) {
  if (isOpen()) socket!.send(data);
  else if (socket?.readyState === WebSocket.CONNECTING) outbox = [...outbox, { data, id }].slice(-OUTBOX);
  else return false;
  return true;
}

/** payload = Writer 로 만든 바이트, kind = 종류 번호. topic 뒤에 "\0꼬리표" 를 붙이면 그 App 에게만 */
export function sendMessage(topic: string, kind: number, payload: Iterable<number>) {
  const writer = new Writer();
  writer.u8(2);
  writer.str(topic);
  writer.u8(kind);
  writer.bytes(payload);
  return send(writer.result());
}

/** app: 그 App 에게만 (게이트웨이가 처리기의 서비스 · 액션 · 발행을 그 App 에게 보낸다) */
export function rpc(method: string, params: Reply = {}, timeoutMs = 10000, app = ''): Promise<any> {
  const id = ++sequence;
  return new Promise((resolve, reject) => {
    const timer = setTimeout(() => settle(id, undefined, `${method} timeout`), timeoutMs);
    pendings.set(id, { resolve, reject, timer });
    if (!send(JSON.stringify({ id, method, params, lang: document.documentElement.lang, app: app || undefined }), id)) settle(id, undefined, 'websocket not connected');
  });
}
function settle(id: number, value: unknown, error = 'rpc failed') {
  const pending = pendings.get(id);
  if (!pending) return;
  pendings.delete(id);
  outbox = outbox.filter((one) => one.id !== id);  // 실패했다고 한 명령이 붙은 뒤에 나가면 안 된다
  clearTimeout(pending.timer);
  if (value) pending.resolve(value); else pending.reject(new Error(error));
}

export function onEvent(name: string, callback: (params: Reply) => void) {
  if (!eventHandlers.has(name)) eventHandlers.set(name, new Set());
  eventHandlers.get(name)!.add(callback);
  return () => eventHandlers.get(name)?.delete(callback);
}

/** 듣는 것의 목록을 알리면 게이트웨이가 마지막 것부터 준다. fresh: 받아 둔 것을 비웠다 — 처음부터 다시 받는다 */
function tellListening(fresh = false) {
  if (isOpen()) socket!.send(JSON.stringify({ type: 'listen', fresh, topics: [...onDemand.keys()] }));
}
/** 이 화면이 고른 App 들 (이름): 게이트웨이는 고른 App 의 것만 로봇에서 받는다 (여러 화면이 고른 것을 합친다) */
let picked: string[] = [];
function tellPicked() {
  if (isOpen() && picked.length) socket!.send(JSON.stringify({ type: 'apps', names: picked }));
}
export function pickApps(names: string[]) {
  picked = names;
  tellPicked();
}
export function listenOnDemand(topic: string, change: 1 | -1) {
  const count = (onDemand.get(topic) ?? 0) + change;
  if (count > 0) onDemand.set(topic, count); else onDemand.delete(topic);
  if (count === (change > 0 ? 1 : 0)) tellListening();
}

/** 다 모이면 메시지를, 아니면 null. 작은 토픽이 조각 사이에 온다 */
function joinPart(buffer: ArrayBuffer) {
  const head = new DataView(buffer), number = head.getUint32(1, true), offset = head.getUint32(5, true), total = head.getUint32(9, true), bytes = new Uint8Array(buffer, 13);
  if (offset === 0) {
    const reader = new Reader(buffer.slice(13));
    reader.u8();
    const [topic, origin = ''] = reader.str().split('\0');
    joining = { number, topic, origin, body: new Uint8Array(total), got: 0 };
  }
  if (joining?.number !== number || joining.got !== offset) return null;  // 그만 듣기로 한 것의 남은 조각
  joining.body.set(bytes, offset);
  joining.got += bytes.length;
  listener.progress(joining.topic);
  if (joining.got < total) return null;
  const whole = joining.body.buffer;
  joining = null;
  return whole;
}
/** 그 토픽의 큰 메시지가 어디까지 왔나 (%). null = 오는 중이 아니다 */
export function receiving(topic: string, origin = ''): { from: 'robot' | 'gateway'; percent: number } | null {
  const same = (item: { topic: string; origin: string }) => item.topic === topic && (!origin || !item.origin || item.origin === origin);
  const percent = (part: number) => Math.min(99, Math.floor(100 * part));
  if (joining && same(joining)) return { from: 'gateway', percent: percent(joining.got / joining.body.length) };
  const item = incoming.find(same);
  return item ? { from: 'robot', percent: percent(item.part) } : null;
}

function takeFrame(buffer: ArrayBuffer) {
  const whole = new Uint8Array(buffer, 0, 1)[0] === PART ? joinPart(buffer) : buffer;
  if (!whole) return;
  let frame: Frame;
  try { frame = decodeFrame(whole); } catch (error) { console.error('frame decode', error); return; }
  if (frame.type === RPC_MESSAGE) return settle(frame.id!, frame.value);
  if (frame.type !== 1) return;
  frame.origin ||= self;
  if (joining?.topic === frame.topic && (!joining.origin || joining.origin === frame.origin)) joining = null;  // 보내던 것을 버리고 새 것을 통째로 보냈다
  listener.frame(frame);
}

function takeText(message: TextMessage) {
  if (message.id !== undefined && pendings.has(message.id)) return settle(message.id, message.ok ? message.result ?? {} : null, message.error || undefined);
  if (typeof message.event === 'string') {
    for (const callback of eventHandlers.get(message.event) ?? []) {
      try { callback(message.params ?? {}); } catch (error) { console.error(error); }
    }
  } else if (message.type === 'incoming') {
    const before = incoming;
    incoming = message.items!;
    for (const { topic } of [...before, ...incoming]) listener.progress(topic);
  } else if (message.type === 'changed') {
    if (joining?.topic === message.topic) joining = null;
    listener.changed(message.topic!, message.origin!);
  } else if (message.type === 'robot') {
    const connected = Boolean(message.connected);
    if (!connected) forgetParts();
    else if (appWasAway) tellListening(true);
    appWasAway = !connected;
    listener.app(connected);
  }
}
function forgetParts() { joining = null; incoming = []; }

/** 한 번 부른다: 끊기면 1 초마다 다시 붙는다 */
export function connect(to: GatewayListener) {
  listener = to;
  const now = socket = new WebSocket(`${location.protocol === 'https:' ? 'wss' : 'ws'}://${location.host}/ws?parts=1`);
  now.binaryType = 'arraybuffer';
  now.onopen = () => {
    tellListening();
    tellPicked();
    listener.open();
    rpc('viz/self').then((app) => { if (app?.name && app?.id) self = `${app.name}#${app.id}`; }).catch(() => {});
    for (const { data } of outbox.splice(0)) now.send(data);
  };
  now.onclose = () => {
    forgetParts();
    listener.close();
    for (const id of [...pendings.keys()]) settle(id, undefined, 'websocket closed');
    // viz 를 다시 켜면 세션이 끝난다 → PIN 화면으로
    fetch('/builtin_views.json', { cache: 'no-store' }).then((response) => { if (response.status === 401) location.reload(); }).catch(() => {});
    setTimeout(connect, 1000, to);
  };
  now.onerror = () => now.close();
  now.onmessage = ({ data }) => {
    if (typeof data !== 'string') return takeFrame(data);
    try { takeText(JSON.parse(data)); } catch (error) { console.error(error); }
  };
}
