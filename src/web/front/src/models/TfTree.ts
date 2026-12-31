// TF: 프레임들의 나무. 부모에서 본 자식의 자리를 들고, 두 프레임 사이의 변환을 셈한다
import type { Messages, Quaternion } from '../messages/index.ts';
import { compose, type Transform, type Transform3d, yawOf } from '../utils/geometry.ts';

const DEEPEST = 64;  // 고리가 있어도 멈춘다

/** 부모 프레임에서 본 이 프레임. z: 높이, q: 회전 전체 */
interface Link { parent: string; x: number; y: number; z: number; yaw: number; q: Quaternion }

export class TfTree {
  private readonly links = new Map<string, Link>();

  /** tf · tf_static 의 메시지 */
  receive(transforms: Messages[3]['transforms']) {
    for (const { child, header, translation: { x, y, z }, rotation } of transforms) this.links.set(child, { parent: header.frame, x, y, z, yaw: yawOf(rotation), q: rotation });
  }
  clear() { this.links.clear(); }

  /** 자식 이름으로 들어 있어, 부모로만 나오는 뿌리 (map — SLAM · 위치 추정이 map → odom 을 낼 때) 도 넣는다 */
  frames() { return [...new Set([...this.links.keys(), ...[...this.links.values()].map(({ parent }) => parent)])]; }

  /** target 에서 본 source. 이어지지 않았으면 null */
  lookup(target: string, source: string, depth = 0): Transform | null {
    if (target === source) return { x: 0, y: 0, z: 0, yaw: 0 };
    if (depth > DEEPEST) return null;
    const link = this.links.get(source);
    if (!link) return null;
    const parent = this.lookup(target, link.parent, depth + 1);
    return parent && compose(parent, link);
  }

  /** 기울기 (roll · pitch) 도 담아 */
  lookup3d(target: string, source: string): Transform3d | null {
    let r = [1, 0, 0, 0, 1, 0, 0, 0, 1], t = [0, 0, 0], at = source;
    for (let depth = 0; at !== target; ++depth) {
      const link = this.links.get(at);
      if (!link || depth > DEEPEST) return null;
      const { x: qx, y: qy, z: qz, w: qw } = link.q;
      const m = [1 - 2 * (qy * qy + qz * qz), 2 * (qx * qy - qz * qw), 2 * (qx * qz + qy * qw),
        2 * (qx * qy + qz * qw), 1 - 2 * (qx * qx + qz * qz), 2 * (qy * qz - qx * qw),
        2 * (qx * qz - qy * qw), 2 * (qy * qz + qx * qw), 1 - 2 * (qx * qx + qy * qy)];
      const nr: number[] = [], nt: number[] = [];
      for (let i = 0; i < 3; ++i) {  // 부모 ← 자식: m · (r, t) + 그 링크의 자리
        for (let j = 0; j < 3; ++j) nr[i * 3 + j] = m[i * 3] * r[j] + m[i * 3 + 1] * r[3 + j] + m[i * 3 + 2] * r[6 + j];
        nt[i] = m[i * 3] * t[0] + m[i * 3 + 1] * t[1] + m[i * 3 + 2] * t[2] + [link.x, link.y, link.z || 0][i];
      }
      r = nr, t = nt, at = link.parent;
    }
    return { r, t };
  }
}
