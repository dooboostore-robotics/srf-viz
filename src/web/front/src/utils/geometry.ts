// 자리와 방향의 셈
import type { Camera, Projected } from '../draw/scene3d.ts';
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

/** 3D 의 한 점이 화면의 어디에 보이나. null = 눈에 nearest (m) 보다 가깝거나 눈 뒤다. 그래픽카드의 식 (draw/points3d.ts 의 PROJECT) 과 같다 */
export function project({ yaw, pitch, distance, tx, ty, tz }: Camera, width: number, height: number, x: number, y: number, z: number, nearest: number): Projected | null {
  const dx = x - tx, dy = y - ty, dz = z - tz, cy = Math.cos(yaw), sy = Math.sin(yaw), cp = Math.cos(pitch), sp = Math.sin(pitch);
  const ry = cy * dy - sy * dx, depth = ry * sp - dz * cp + distance;
  if (depth <= nearest) return null;
  const scale = Math.min(width, height) * 0.95 / depth;
  return { x: width / 2 + (cy * dx + sy * dy) * scale, y: height * 0.56 - (ry * cp + dz * sp) * scale, depth };
}
