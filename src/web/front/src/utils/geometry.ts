// 자리와 방향의 셈
import type { Quaternion } from '../messages/index.ts';

/** 바닥에서 본 자리: 기울기 (roll · pitch) 는 보지 않는다 */
export interface Flat { x: number; y: number; z?: number; yaw: number }
export interface Transform extends Flat { z: number }
/** 기울기까지: r = 3×3 행 우선, t = [x, y, z] */
export interface Transform3d { r: number[]; t: number[] }

export function yawOf({ x, y, z, w }: Quaternion) {
  return Math.atan2(2 * (w * z + x * y), 1 - 2 * (y * y + z * z));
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

export function transformPoint(transform: Flat | null, x: number, y: number) {
  if (!transform) return { x, y };
  const cos = Math.cos(transform.yaw);
  const sin = Math.sin(transform.yaw);
  return { x: transform.x + cos * x - sin * y, y: transform.y + sin * x + cos * y };
}
