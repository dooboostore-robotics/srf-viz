// The line at the top left: where the robot that is followed stands, and the pointer on the map. The height of a drone is a number only here
import type { AppService } from '../services/AppService.ts';
import type { DrawingService } from '../services/DrawingService.ts';
import type { DrawnAppService } from '../services/DrawnAppService.ts';
import type { TargetService } from '../services/TargetService.ts';
import { tr } from '../utils/i18n.ts';

export class AppReadout {
  constructor(private readonly context: CanvasRenderingContext2D, private readonly drawing: DrawingService, private readonly apps: AppService, private readonly targets: TargetService, private readonly drawn: DrawnAppService) {}

  draw(cursor?: { x: number; y: number } | null): void {
    const { context } = this, parts = this.drawing.withApp(this.drawn.followed(), () => this.robot());
    if (cursor) parts.push(tr('srf-viz.viewer.cursor', cursor.x.toFixed(2), cursor.y.toFixed(2)));
    if (!parts.length) return;
    const text = parts.join('   ·   ');
    context.font = '12px ui-monospace, monospace';
    context.fillStyle = 'rgba(10, 14, 20, 0.7)';
    context.fillRect(8, 8, context.measureText(text).width + 12, 20);
    context.fillStyle = '#c9d4e3';
    context.fillText(text, 14, 22);
  }

  /** without map → odom (SLAM is idle) where it is in odom, and it says so */
  private robot(): string[] {
    const state = this.drawing.state(), inMap = state.tf.lookup('map', 'base_link'), pose = inMap || state.tf.lookup('odom', 'base_link') || state.robotPose();
    if (!pose) return [];
    const reference = this.targets.reference(), name = reference ? `★ ${this.apps.label(reference)}` : tr('srf-viz.common.robot_2');
    return [`${name}${inMap ? '' : ' (odom)'}  x ${pose.x.toFixed(2)}  y ${pose.y.toFixed(2)}  z ${(pose.z || 0).toFixed(2)} m  yaw ${(pose.yaw * 180 / Math.PI).toFixed(0)}°`];
  }
}
