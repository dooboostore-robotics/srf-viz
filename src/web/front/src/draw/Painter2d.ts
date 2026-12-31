// Shapes on the 2D view, seen from above. Where the view looks is the business of its owner (screen)
import type { DrawingService } from '../services/DrawingService.ts';
import { transformPoint, yawOf } from '../utils/geometry.ts';
import type { GridImage, OccupancyGrid } from './GridImage.ts';

interface Spot { x: number; y: number }
interface Screen { toScreen(x: number, y: number): Spot; toWorld(x: number, y: number): Spot; /** pixels a metre */ scale(): number }

export class Painter2d {
  constructor(private readonly context: CanvasRenderingContext2D, private readonly screen: Screen, private readonly drawing: DrawingService) {}

  floor(): void {
    const { context } = this;
    const { clientWidth: width, clientHeight: height } = context.canvas, scale = this.screen.scale();
    const topLeft = this.screen.toWorld(0, 0);
    const bottomRight = this.screen.toWorld(width, height);
    const minX = Math.min(topLeft.x, bottomRight.x);
    const maxX = Math.max(topLeft.x, bottomRight.x);
    const minY = Math.min(topLeft.y, bottomRight.y);
    const maxY = Math.max(topLeft.y, bottomRight.y);
    let step = 1;
    if (scale < 15) step = 5;
    else if (scale > 120) step = 0.5;
    if (!Number.isFinite(step) || step <= 0) return;
    context.lineWidth = 1;
    context.strokeStyle = '#141c27';
    context.beginPath();
    for (let x = Math.ceil(minX / step) * step; x <= maxX; x += step) {
      const screen = this.screen.toScreen(x, 0);
      context.moveTo(screen.x, 0);
      context.lineTo(screen.x, height);
    }
    for (let y = Math.ceil(minY / step) * step; y <= maxY; y += step) {
      const screen = this.screen.toScreen(0, y);
      context.moveTo(0, screen.y);
      context.lineTo(width, screen.y);
    }
    context.stroke();
    const origin = this.screen.toScreen(0, 0);
    context.strokeStyle = '#26364a';
    context.beginPath();
    context.moveTo(origin.x - 10, origin.y); context.lineTo(origin.x + 10, origin.y);
    context.moveTo(origin.x, origin.y - 10); context.lineTo(origin.x, origin.y + 10);
    context.stroke();
  }

  grid(message: string | OccupancyGrid, builder: GridImage, alpha: number): void {
    const { context } = this;
    const grid = typeof message === 'string' ? this.drawing.state().last(8, message) : message;
    if (!grid) return;
    const transform = this.drawing.state().frameTransform(grid.header.frame);
    if (!transform) return;
    const origin = transformPoint(transform, grid.origin.position.x, grid.origin.position.y);
    const originScreen = this.screen.toScreen(origin.x, origin.y);
    context.save();
    context.globalAlpha = alpha;
    context.translate(originScreen.x, originScreen.y);
    context.rotate(-(transform.yaw + yawOf(grid.origin.orientation)));
    context.scale(this.screen.scale(), -this.screen.scale());
    context.imageSmoothingEnabled = false;
    const image = builder(grid);
    if (!image) {
      context.restore();
      return;
    }
    context.drawImage(image, 0, 0, grid.width * grid.resolution, grid.height * grid.resolution);
    context.restore();
  }

  arrow(origin: Spot, yaw: number, length: number, color: string, label?: string): void {
    const { context } = this;
    const tip = { x: origin.x + Math.cos(yaw) * length, y: origin.y - Math.sin(yaw) * length };
    context.strokeStyle = color;
    context.lineWidth = 2;
    context.beginPath();
    context.moveTo(origin.x, origin.y);
    context.lineTo(tip.x, tip.y);
    context.stroke();
    const angle = Math.atan2(tip.y - origin.y, tip.x - origin.x);
    context.beginPath();
    context.moveTo(tip.x, tip.y);
    context.lineTo(tip.x - Math.cos(angle - 0.4) * 7, tip.y - Math.sin(angle - 0.4) * 7);
    context.lineTo(tip.x - Math.cos(angle + 0.4) * 7, tip.y - Math.sin(angle + 0.4) * 7);
    context.closePath();
    context.fillStyle = color;
    context.fill();
    if (label) {
      context.font = '11px system-ui';
      context.fillText(label, tip.x + 6, tip.y - 4);
    }
  }
}
