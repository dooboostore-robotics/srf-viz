// srf/apps 에 실려 오는 것 (srf-engine 의 net_peer.cpp)
export interface Link { dir: 'in' | 'out'; id: string; app: string; endpoint: string; rtt_ms: number; tx_rate: number; rx_rate: number; tx_bytes: number; rx_bytes: number; dropped: number; queued: number; queued_bytes: number }
export interface AppId { app: string; id: string }
export interface AppInfo extends AppId {
  protocol: number;
  listen?: number;
  servers?: { name: string; address: string; connect: boolean; at?: string; fallback?: { servers: string[] } }[];
  authenticated?: boolean;
  relay?: { enabled: boolean; filter: { apps: string[]; servers: string[] | true } };
  links?: Link[];
  clocks?: { id: string; text: string; simulated?: boolean; off?: boolean }[];
}
// srf/apps/<id> 의 답
export interface AppDetail extends AppInfo { publishes?: string[]; subscribes?: string[]; services?: string[] }
export interface FoundApp { name: string; host: string; port: number; auth?: boolean }
export interface Discovered { port?: number; self?: string; self_id?: string; apps?: FoundApp[] }

/** 게이트웨이의 꼬리표 (이름#id 16 자리) */
export const originOf = ({ app, id }: AppId) => `${app}#${id}`;
