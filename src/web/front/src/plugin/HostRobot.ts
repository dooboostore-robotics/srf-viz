// host 의 로봇: 어디에 있나 (TF), 어떻게 생겼나 (URDF), 바퀴와 팔에게 시키는 것. 그리는 중이면 그 App 의, 아니면 기준 ★ 의 로봇
import { Inject, Sim } from '@dooboostore/simple-boot';
import { mat4Apply } from '../draw/mat4.ts';
import { Urdf } from '../models/Urdf.ts';
import { CommandService } from '../services/CommandService.ts';
import { DrawingService } from '../services/DrawingService.ts';
import { NoticeService } from '../services/NoticeService.ts';
import { RobotModelService } from '../services/RobotModelService.ts';
import { TargetService } from '../services/TargetService.ts';
import { transformPoint, yawOf } from '../utils/geometry.ts';

type Model = RobotModelService;

export namespace HostRobot {
  export const SYMBOL = Symbol.for('HostRobot');
}
export type HostRobot = InstanceType<ReturnType<typeof hostRobot>>;

export default function hostRobot(container: symbol) {
  @Sim({ symbol: HostRobot.SYMBOL, container })
  class HostRobotImpl {
    constructor(@Inject({ symbol: DrawingService.SYMBOL }) readonly drawing: DrawingService, @Inject({ symbol: RobotModelService.SYMBOL }) readonly model: RobotModelService,
      @Inject({ symbol: CommandService.SYMBOL }) readonly commands: CommandService, @Inject({ symbol: NoticeService.SYMBOL }) readonly notices: NoticeService,
      @Inject({ symbol: TargetService.SYMBOL }) readonly targets: TargetService) {}

    face() {
      const { drawing, model, commands } = this;
      return {
        robotPose: () => drawing.state().robotPose(),
        lookup: (target: string, source: string) => drawing.state().tf.lookup(target, source),
        /** frame → 고정 frame (map, 없으면 odom) 에서의 자리: 표시가 메시지의 frame 을 옮길 때 */
        frameTransform: (frame: string) => drawing.state().frameTransform(frame),
        frameTransform3d: (frame: string) => drawing.state().frameTransform3d(frame),
        tfFrames: () => drawing.state().tf.frames(),
        transformPoint,
        yawOf,
        mat4Apply,

        armPoints: () => model.armPoints(),
        isArmLink: Urdf.isArmLink,
        urdfJointAxes: () => model.jointAxes(),
        urdfLinkFrames: () => model.linkFrames(),
        urdfLinkTransform: (name: string) => model.transforms()?.get(name) ?? null,
        urdfTransforms: (...positions: Parameters<Model['transforms']>) => model.transforms(...positions),
        urdfVisuals: (...transforms: Parameters<Model['visuals']>) => model.visuals(...transforms),
        urdfMeshItems: (...which: Parameters<Model['meshItems']>) => model.meshItems(...which),
        urdfPrimitives: (...which: Parameters<Model['primitives']>) => model.primitives(...which),
        urdfBoxes: (...which: Parameters<Model['boxes']>) => model.boxes(...which),
        urdfPosedLinks: (...path: Parameters<Model['posedLinks']>) => model.posedLinks(...path),
        urdfArmOrigin: () => model.armOrigin(),
        urdfWorkspace: (...reach: Parameters<Model['workspace']>) => model.workspace(...reach),

        /** 대상 모두에게, 마지막에 꼬리표들을 주면 그들에게 */
        publishTwistToTargets: (...twist: Parameters<CommandService['publishTwistToTargets']>) => commands.publishTwistToTargets(...twist),
        setArmTorque: (on: boolean) => this.ask('arm torque', 'arm/set_torque', { on: Boolean(on) }),
        stopArm: () => {
          this.targets.refuseWaiting();
          return this.ask('arm stop', 'arm/stop', undefined, this.targets.reference());  // 기준이 정해지기를 기다리지 않는다
        },
        resetArm: (target: unknown) => this.ask('arm reset', 'arm/reset', { target }),
        beep: (frequency: number, duration: number) => this.ask('buzzer', 'buzzer', { frequency: Number(frequency), duration: Number(duration) }),
      };
    }

    /** 안 됐으면 알리고 { success: false } */
    private ask(what: string, method: string, params?: object, app?: string) {
      return this.commands.callService(method, params, { app }).catch((error: Error) => {
        this.notices.show(`${what}: ${error.message}`);
        return { success: false };
      });
    }
  }
  return HostRobotImpl;
}
