// E-STOP (토크가 풀린다) 과 E-PAUSE (토크를 쥔 채 멈춘다): 게이트웨이에게 상태를 묻고, 누르고, 푼다
//   상태는 게이트웨이가 든다 (core EStopModel): 브라우저 · Qt · 터미널이 모두 같은 말을 한다. 누르기 전에 묻지 않고, 다른 일 뒤에서 기다리지 않는다
import { Inject, Sim } from '@dooboostore/simple-boot';
import { Subject, type ConstructorType, type Observable } from '@dooboostore/core';
import { t, type Said } from '../utils/i18n.ts';
import { NoticeService } from './NoticeService.ts';
import { ServiceService } from './ServiceService.ts';
import { TargetService } from './TargetService.ts';

export namespace EStopService {
  export const SYMBOL = Symbol.for('EStopService');
  export type Kind = 'e_stop' | 'e_pause';
  export const LEVEL = { e_stop: '0', e_pause: '1' } as const;  // srf-engine 의 EStop::ReleaseTorque, EStop::HoldTorque
  /** press: 이 로봇에서 마지막으로 누른 것. none: E-STOP 이 없는 App */
  export interface Robot { id: string; label: string; text: string; tooltip: string; press: string; pause_tooltip: string; level: '' | '0' | '1'; on: boolean; alarm: boolean; unknown: boolean; resettable: boolean; reachable: boolean; none: boolean }
}

export interface EStopService {
  /** 한 번, 화면이 켜질 때: 상태를 묻기 시작한다 */
  start(): void;
  /** App 의 id 로. undefined = 아직 모른다 */
  robot(id: string): EStopService.Robot | undefined;
  /** 게이트웨이가 답하지 않는다: 들고 있는 상태는 옛 것이다 */
  silent(): boolean;
  /** 모두에게 누르는 단추의 설명 */
  tooltip(kind: EStopService.Kind): string;
  /** all: 붙어 있는 로봇 모두, 대상으로 골랐는지와 상관없이. 못 보냈으면 알린다 */
  press(kind: EStopService.Kind, whom: { id: string } | { all: true }): void;
  /** 누르려 했지만 보낼 곳이 없다고 알린다 */
  notSent(kind: EStopService.Kind, why: Said): void;
  /** 이 사람이 본 누름 (robot.press) 만 푼다: 그 사이 누가 또 눌렀으면 로봇이 거절한다 */
  reset(robot: EStopService.Robot): void;
  /** 상태를 새로 들었거나, 게이트웨이가 답하지 않는다 */
  readonly changes: Observable<void>;
}

const NOT_SENT_MS = 10000;  // 다른 알림보다 오래

interface State { tooltip: string; pause_tooltip: string; robots: EStopService.Robot[] }

export default (container: symbol): ConstructorType<EStopService> => {
  @Sim({ symbol: EStopService.SYMBOL, container })
  class EStopServiceImpl implements EStopService {
    private state: State = { tooltip: '', pause_tooltip: '', robots: [] };
    private unanswered = false;
    readonly changes = new Subject<void>();

    constructor(@Inject({ symbol: ServiceService.SYMBOL }) private readonly services: ServiceService, @Inject({ symbol: NoticeService.SYMBOL }) private readonly notices: NoticeService,
      @Inject({ symbol: TargetService.SYMBOL }) private readonly targets: TargetService) {}

    start() {
      setInterval(() => {
        this.call('e_stop/state').then((state) => this.hear(state), () => {
          this.unanswered = true;
          this.changes.next();
        });
      }, 500);
    }

    robot(id: string) { return this.state.robots.find((one) => one.id && one.id === id); }
    silent() { return this.unanswered; }
    tooltip(kind: EStopService.Kind) { return kind === 'e_stop' ? this.state.tooltip : this.state.pause_tooltip; }

    press(kind: EStopService.Kind, whom: { id: string } | { all: true }) {
      this.targets.refuseWaiting();
      this.ask('e_stop/press', { ...whom, level: EStopService.LEVEL[kind] }, (why) => this.refusal(kind, why));
    }
    notSent(kind: EStopService.Kind, why: Said) { this.notices.show(this.refusal(kind, why), NOT_SENT_MS); }
    reset({ id, press }: EStopService.Robot) { this.ask('e_stop/reset', { id, press }, (why) => why); }

    private refusal(kind: EStopService.Kind, why: Said) { return kind === 'e_stop' ? t('srf-viz.e_stop.not_sent', why) : t('srf-viz.e_pause.not_sent', why); }

    private call(method: string, params: object = {}) { return this.services.call<State>(method, params, { timeoutMs: 2000, app: '' }); }

    /** 게이트웨이는 바로 답한다. 답이 없으면 누른 것이 나가지 않았다: 그렇다고, 무엇을 하면 되는지 알린다 */
    private ask(method: string, params: object, failed: (why: string) => Said) {
      this.call(method, params).then((state) => this.hear(state), (error: Error) => this.notices.show(failed(error.message), NOT_SENT_MS));
    }

    private hear(state: State) {
      this.unanswered = false;
      this.state = state;
      this.changes.next();
    }
  }
  return EStopServiceImpl;
};
