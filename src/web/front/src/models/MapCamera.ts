// 2D 화면이 보는 자리: 가운데 (cx, cy, m) · 배율 (1 m 가 몇 픽셀) · 화면 크기 (픽셀). x 는 오른쪽, y 는 위
import { clamp } from '../utils/math.ts';

export namespace MapCamera {
  export interface Spot { x: number; y: number }
  export interface Box { minX: number; minY: number; maxX: number; maxY: number }
}

const clampScale = (scale: number) => clamp(scale, 5, 4000);

export class MapCamera {
  cx = 0;
  cy = 0;
  scale = 60;
  width = 0;
  height = 0;

  toScreen(x: number, y: number): MapCamera.Spot { return { x: this.width / 2 + (x - this.cx) * this.scale, y: this.height / 2 - (y - this.cy) * this.scale }; }
  toWorld(x: number, y: number): MapCamera.Spot { return { x: this.cx + (x - this.width / 2) / this.scale, y: this.cy - (y - this.height / 2) / this.scale }; }

  look(scale: number, cx: number, cy: number) { Object.assign(this, { scale: clampScale(scale), cx, cy }); }

  /** 끈 만큼 (픽셀) 지도가 따라온다 */
  pan(dx: number, dy: number) {
    this.cx -= dx / this.scale;
    this.cy += dy / this.scale;
  }

  /** 화면의 그 자리는 그대로 둔 채 크게 · 작게 */
  zoom(factor: number, { x, y }: MapCamera.Spot) {
    const before = this.toWorld(x, y);
    this.scale = clampScale(this.scale * factor);
    const after = this.toWorld(x, y);
    this.cx += before.x - after.x;
    this.cy += before.y - after.y;
  }

  /** 그리로 조금씩: 그림마다 부른다 */
  follow({ x, y }: MapCamera.Spot) {
    this.cx += (x - this.cx) * 0.15;
    this.cy += (y - this.cy) * 0.15;
  }

  fit({ minX, minY, maxX, maxY }: MapCamera.Box) {
    this.cx = (minX + maxX) / 2;
    this.cy = (minY + maxY) / 2;
    this.scale = Math.min(this.width, this.height) / Math.max(maxX - minX, maxY - minY, 1) * 0.9 || 60;  // 60: 아직 그린 적이 없어 크기를 모른다
  }
}
