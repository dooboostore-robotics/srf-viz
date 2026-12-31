// The names over the robots, when several are drawn. Green with ★ = the reference, in a box = a target, pale = neither
import type { AppService } from '../services/AppService.ts';
import type { DrawingService } from '../services/DrawingService.ts';
import type { DrawnAppService } from '../services/DrawnAppService.ts';
import type { TargetService } from '../services/TargetService.ts';

interface Spot { x: number; y: number }

export class AppTags {
  constructor(private readonly context: CanvasRenderingContext2D, private readonly drawing: DrawingService, private readonly apps: AppService, private readonly targets: TargetService, private readonly drawn: DrawnAppService) {}

  /** last, on top: the map of the next robot would cover them */
  draw(project: (x: number, y: number, z: number) => Spot | null): void {
    if (this.apps.size() < 2) return;
    const placed: Spot[] = [];
    for (const app of this.drawn.all()) this.drawing.withApp(app, () => {
      const pose = app?.state.robotPose(), projected = pose && project(pose.x, pose.y, app!.state.robotHeight() + 0.45);
      if (!projected) return;
      const at = { x: projected.x, y: projected.y };
      while (placed.some((tag) => Math.abs(tag.x - at.x) < 90 && Math.abs(tag.y - at.y) < 14)) at.y -= 15;
      placed.push(at);
      this.tag(at, app!.origin);
    });
  }

  private tag({ x, y }: Spot, origin: string) {
    const { context } = this;
    const reference = origin === this.targets.reference();
    const targeted = reference || this.targets.origins().includes(origin);
    const text = (reference ? '★ ' : '') + this.apps.label(origin);
    context.font = targeted ? '700 12px system-ui' : '500 12px system-ui';
    if (targeted) {
      context.lineWidth = 2;
      context.strokeStyle = reference ? '#7dffb2' : '#eaf2ff';
      context.strokeRect(x + 8, y - 25, context.measureText(text).width + 8, 18);
    }
    context.lineWidth = 3;
    context.strokeStyle = 'rgba(8, 11, 16, 0.85)';
    context.strokeText(text, x + 12, y - 12);
    context.fillStyle = reference ? '#7dffb2' : targeted ? '#eaf2ff' : 'rgba(234, 242, 255, 0.6)';
    context.fillText(text, x + 12, y - 12);
  }
}
