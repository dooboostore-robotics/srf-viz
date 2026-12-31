// 좌표: TF 나무에서 프레임 사이의 변환. 지금 그리는 App 의 tf · 마지막 값으로 본다 (state.ts)
import type { Messages, Quaternion } from '../messages/index.ts';
import { latest, type Link, state } from './state.ts';

/** 바닥에서 본 자리: 기울기 (roll · pitch) 는 보지 않는다 */
export interface Flat { x: number; y: number; z?: number; yaw: number }
export interface Transform extends Flat { z: number }

export function yawOf({ x, y, z, w }: Quaternion) {
  return Math.atan2(2 * (w * z + x * y), 1 - 2 * (y * y + z * z));
}

export function applyTransforms(transforms: Messages[3]['transforms'], into: Map<string, Link>) {
  for (const transform of transforms) {
    into.set(transform.child, {
      parent: transform.header.frame,
      x: transform.translation.x,
      y: transform.translation.y,
      z: transform.translation.z,  // 높이 (나는 로봇: base_footprint → base_link). 기울기 (roll · pitch) 는 보지 않는다
      yaw: yawOf(transform.rotation),
      q: transform.rotation,  // 회전 전체 — 기울어진 프레임 (카메라) 의 점을 3D 로 옮길 때 (frameTransform3d)
    });
  }
}

export function compose(first: Flat, second: Flat): Transform {
  const cos = Math.cos(first.yaw);
  const sin = Math.sin(first.yaw);
  return {
    x: first.x + cos * second.x - sin * second.y,
    y: first.y + sin * second.x + cos * second.y,
    z: (first.z || 0) + (second.z || 0),
    yaw: first.yaw + second.yaw,
  };
}

export function lookup(target: string, source: string, depth = 0): Transform | null {
  if (target === source) return { x: 0, y: 0, z: 0, yaw: 0 };
  if (depth > 64) return null;
  const link = state.tf.get(source);
  if (!link) return null;
  const parent = lookup(target, link.parent, depth + 1);
  if (!parent) return null;
  return compose(parent, link);
}

export function transformPoint(transform: Flat | null, x: number, y: number) {
  if (!transform) return { x, y };
  const cos = Math.cos(transform.yaw);
  const sin = Math.sin(transform.yaw);
  return { x: transform.x + cos * x - sin * y, y: transform.y + sin * x + cos * y };
}

// frame → 고정 frame (map, 없으면 frameTransform 처럼 odom) 의 3D 변환 {r: 3×3 행 우선, t: [x, y, z]} — 기울기 (roll · pitch) 도 담는다
export function frameTransform3d(frame: string) {
  const chain = (target: string) => {
    let r = [1, 0, 0, 0, 1, 0, 0, 0, 1], t = [0, 0, 0], at = frame;
    for (let depth = 0; at !== target; ++depth) {
      const link = state.tf.get(at);
      if (!link || depth > 64) return null;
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
  };
  if (!frame) return null;
  const inMap = chain('map');
  if (inMap) return inMap;
  const slam = latest(2, 'slam_status');
  if (slam && slam.data === 'localization') return null;
  return chain('odom');
}

export function frameTransform(frame: string): Transform | null {
  if (!frame || frame === 'map') return { x: 0, y: 0, z: 0, yaw: 0 };
  const inMap = lookup('map', frame);
  if (inMap) return inMap;
  const slam = latest(2, 'slam_status');
  const mode = slam && typeof slam.data === 'string' ? slam.data : '';
  if (mode === 'localization') {
    // 아직 map→odom이 없다 = 위치를 잡는 중. odom 기준으로 그리면 엉뚱한 곳에 보이므로 숨긴다.
    return null;
  }
  // idle/mapping: map→odom이 없을 때는 odom 기준으로 그린다.
  return lookup('odom', frame);
}

export function robotPose(): Flat | null {
  const direct = lookup('map', 'base_footprint');
  if (direct) return direct;
  const odom = latest(6, 'odom');
  if (!odom) return null;
  const pose = {
    x: odom.pose.position.x,
    y: odom.pose.position.y,
    yaw: yawOf(odom.pose.orientation),
  };
  const odomMap = lookup('map', odom.header.frame);
  return odomMap ? compose(odomMap, pose) : pose;
}

// 떠 있는 높이 (드론 · 손에 든 카메라): base_footprint 는 바닥에 남으므로 base_link 로 본다
export const robotHeight = () => (lookup('map', 'base_link') || lookup('odom', 'base_link'))?.z || 0;
