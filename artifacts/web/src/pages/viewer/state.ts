// 화면이 들고 있는 값: 토픽의 마지막 메시지, tf, 표시 켜고 끄기. 그리는 동안에는 지금 그리는 App 의 것이다 (viewer 의 withRobot)
import type { Messages, Quaternion } from './messages.ts';

/** 부모 프레임에서 본 이 프레임. z: 높이, q: 회전 전체 */
export interface Link { parent: string; x: number; y: number; z: number; yaw: number; q: Quaternion }
/** 표시 이름 → 켜짐 */
type Settings = Record<string, boolean>;

/** "모두" 의 켜고 끄기 (앱마다의 것은 빼고) */
export const baseSettings: Settings = { grid: true };

export const state = {
  ws: null as WebSocket | null,
  wsOpen: false,
  robotConnected: false,
  latest: new Map<string, unknown>(),
  latestByOrigin: new Map<string, Map<string, unknown>>(),  // 토픽 → (낸 App "이름#id" → 최신 값): 앱 둘이 같은 토픽을 낼 때 가른다. 이 App 안에서 낸 것은 ''
  focus: '',  // 기준 ★ 인 App 의 꼬리표. 비면 모두 (앱 한 대 ws). 정하면 화면 · 플러그인 · 보내는 명령이 그 App 것만
  stats: new Map<string, unknown>(),
  subscribers: new Map<string, unknown>(),
  tf: new Map<string, Link>(),
  drawing: null as { settings: Settings } | null,  // 여럿을 그릴 때 지금 그리는 App. 그동안 settings 는 그 App 의 켜고 끄기도 따른다
  // 표시 켜고 끄기. 코어는 격자만 — 나머지 (지도 · costmap · TF · 로봇 모델 · odom · scan …) 는 플러그인이 host.addOverlay 로 더한다
  //   App 을 그리는 동안에는 "모두" 값 && 그 App 의 값 (왼쪽 Apps 에서 앱마다 끈 것)
  settings: new Proxy(baseSettings, {
    get(target, key: string) {
      const value = target[key];
      return value === true && state.drawing?.settings[key] === false ? false : value;
    },
  }),
};

/** 토픽의 마지막 메시지 (kind: 그 토픽의 종류 번호) */
export const latest = <K extends keyof Messages>(_kind: K, topic: string) => state.latest.get(topic) as Messages[K] | undefined;
