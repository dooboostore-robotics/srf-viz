// 3D 화면이 보는 자리: (tx, ty, tz, m) 를 distance 만큼 떨어져서, yaw · pitch (rad) 로 돌아서 본다 · 화면 크기 (픽셀)
import { project } from '../utils/geometry.ts';
import { clamp } from '../utils/math.ts';

const HOME = { yaw: -0.55, pitch: 0.62, distance: 2.4, tx: 0, ty: 0, tz: 0 };
const NEAREST = 0.08;  // m: 눈에 이보다 가까운 것은 안 그린다
const clampPitch = (pitch: number) => clamp(pitch, 0.12, 1.25), clampDistance = (distance: number) => clamp(distance, 0.15, 12), clampHeight = (z: number) => clamp(z, -2, 15);

export class OrbitCamera {
  yaw = HOME.yaw;
  pitch = HOME.pitch;
  distance = HOME.distance;
  tx = HOME.tx;
  ty = HOME.ty;
  tz = HOME.tz;
  width = 0;
  height = 0;
  private ground: number | null = 0;  // tz 가운데 따라가는 로봇의 높이 몫. null: 아직 모른다 (따라가지 않던 주소로 열었다, tz 에 이미 들어 있다)

  project(x: number, y: number, z: number) {
    const { width, height } = this;
    return width < 2 || height < 2 ? null : project(this, width, height, x, y, z, NEAREST);
  }

  /** project 의 거꾸로: 화면의 한 점이 높이 z 인 수평면과 만나는 곳 · (px, py) 수직선 위에서 그 화면 높이에 오는 z. null = 그런 곳이 없다 (지평선 위) */
  pointer(x: number, y: number): SrfViz.Pointer3d {
    const { yaw, pitch, distance, tx, ty, tz, width, height } = this, k = Math.min(width, height) * 0.95;
    const a = (height * 0.56 - y) / k, b = (x - width * 0.5) / k;
    const cy = Math.cos(yaw), sy = Math.sin(yaw), cp = Math.cos(pitch), sp = Math.sin(pitch);
    return {
      x, y,
      onPlane(z) {
        const dz = z - tz, den = cp - a * sp, ry = (a * (distance - dz * cp) - dz * sp) / den, depth = ry * sp - dz * cp + distance, rx = b * depth;
        return Math.abs(den) >= 1e-6 && depth > NEAREST ? { x: tx + cy * rx - sy * ry, y: ty + sy * rx + cy * ry } : null;
      },
      heightAt(px, py) {
        const ry = -sy * (px - tx) + cy * (py - ty), den = sp + a * cp;
        return Math.abs(den) >= 1e-6 ? tz + (a * (ry * sp + distance) - ry * cp) / den : null;
      },
    };
  }

  /** 끈 만큼 (픽셀) 돌아서 본다 */
  turn(dx: number, dy: number) {
    this.yaw -= dx * 0.008;
    this.pitch = clampPitch(this.pitch - dy * 0.008);
  }

  /** 끈 만큼 (픽셀) 바닥이 따라온다 */
  pan(dx: number, dy: number) {
    const step = this.distance * 0.0016, cy = Math.cos(this.yaw), sy = Math.sin(this.yaw);
    this.tx -= (cy * dx + sy * dy) * step;
    this.ty -= (sy * dx - cy * dy) * step;
  }

  /** factor 배로 멀리 */
  zoom(factor: number) { this.distance = clampDistance(this.distance * factor); }

  raise(dz: number) { this.tz = clampHeight(this.tz + dz); }

  /** 그리로 조금씩: 그림마다 부른다. 손으로 올린 만큼은 로봇의 높이에 더해진 채다 */
  follow({ x, y }: { x: number; y: number }, height: number) {
    const ground = this.ground ?? height, step = (height - ground) * 0.05;
    this.tx += (x - this.tx) * 0.05;
    this.ty += (y - this.ty) * 0.05;
    this.ground = ground + step;
    this.raise(step);
  }

  /** 손으로 올린 만큼 */
  get raised() { return this.tz - (this.ground ?? 0); }

  home() { Object.assign(this, HOME, { ground: 0 }); }

  /** 적어 둔 자리에서. following: 따라가고 있었다 (tz = 손으로 올린 만큼) */
  look({ yaw, pitch, distance, tx, ty, tz }: typeof HOME, following: boolean) {
    Object.assign(this, { yaw, pitch: clampPitch(pitch), distance: clampDistance(distance), tx, ty, tz: clampHeight(tz) });
    if (!following) this.ground = null;
  }
}
