// App 하나가 보내 온 것 (또는 모든 App 의 것을 합친 것): 토픽의 마지막 메시지와 온 수, tf, 그것으로 아는 로봇의 자리
import type { Messages } from '../messages/index.ts';
import { compose, type Flat, type Transform, type Transform3d, yawOf } from '../utils/geometry.ts';
import { TfTree } from './TfTree.ts';

const TF_MESSAGE = 3;
const SHORTEST_MS = 500;  // 이보다 짧게 세면 Hz 가 튄다

/** 한 토픽이 온 수. at: 마지막으로 Hz 를 센 때 (performance.now) */
interface TopicCount { kind: number; count: number; counted: number; hz: number; at: number }

export class AppState {
  readonly latest = new Map<string, unknown>();
  readonly stats = new Map<string, TopicCount>();
  readonly tf = new TfTree();

  receive(topic: string, kind: number, value: unknown) {
    this.latest.set(topic, value);
    let stats = this.stats.get(topic);
    if (!stats) this.stats.set(topic, (stats = { kind, count: 0, counted: 0, hz: 0, at: performance.now() }));
    stats.count += 1;
    stats.kind = kind;
    if (kind === TF_MESSAGE && value) this.tf.receive((value as Messages[3]).transforms);
  }
  forget(topic: string) { this.latest.delete(topic); }
  clear() {
    this.latest.clear();
    this.stats.clear();
    this.tf.clear();
  }

  /** 지난번부터의 Hz. 이따금 부른다 */
  countHz() {
    const now = performance.now();
    for (const stats of this.stats.values()) {
      if (now - stats.at < SHORTEST_MS) continue;
      stats.hz = (stats.count - stats.counted) * 1000 / (now - stats.at);
      stats.counted = stats.count;
      stats.at = now;
    }
  }

  /** 토픽의 마지막 메시지 (kind: 그 토픽의 종류 번호) */
  last<K extends keyof Messages>(_kind: K, topic: string) { return this.latest.get(topic) as Messages[K] | undefined; }

  /** frame → 고정 frame. map, 없으면 (idle · mapping) odom. 위치를 잡는 중 (localization) 이면 odom 으로 그린 것은 엉뚱한 곳에 보이므로 null */
  frameTransform(frame: string): Transform | null {
    if (!frame || frame === 'map') return { x: 0, y: 0, z: 0, yaw: 0 };
    return this.tf.lookup('map', frame) ?? (this.localizing() ? null : this.tf.lookup('odom', frame));
  }
  /** 기울기 (roll · pitch) 도 담아 */
  frameTransform3d(frame: string): Transform3d | null {
    if (!frame) return null;
    return this.tf.lookup3d('map', frame) ?? (this.localizing() ? null : this.tf.lookup3d('odom', frame));
  }

  robotPose(): Flat | null {
    const direct = this.tf.lookup('map', 'base_footprint');
    if (direct) return direct;
    const odom = this.last(6, 'odom');
    if (!odom) return null;
    const pose = { x: odom.pose.position.x, y: odom.pose.position.y, yaw: yawOf(odom.pose.orientation) };
    const odomMap = this.tf.lookup('map', odom.header.frame);
    return odomMap ? compose(odomMap, pose) : pose;
  }
  /** 떠 있는 높이 (드론 · 손에 든 카메라): base_footprint 는 바닥에 남으므로 base_link 로 본다 */
  robotHeight() { return (this.tf.lookup('map', 'base_link') || this.tf.lookup('odom', 'base_link'))?.z || 0; }

  private localizing() { return this.last(2, 'slam_status')?.data === 'localization'; }
}
