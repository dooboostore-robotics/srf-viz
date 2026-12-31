// 액션: 오래 걸리는 일을 시키고 (목표), 그동안 어디까지 왔는지 듣고 (진행), 끝을 듣고 (결과), 그만두게 한다 (취소)
import { Inject, Sim } from '@dooboostore/simple-boot';
import { Subject, type ConstructorType } from '@dooboostore/core';
import { GatewayRepository } from '../repositories/GatewayRepository.ts';
import { CommandService } from './CommandService.ts';
import { ServiceService } from './ServiceService.ts';
import { TargetService } from './TargetService.ts';

/** 목표에 딸려 오는 글. goal = 그 목표를 보낸 부르기의 번호 */
interface Arrived extends GatewayRepository.Text { goal?: number; feedback?: unknown; ok?: boolean; result?: unknown; error?: string; params?: unknown }
/** 보내고 아직 안 끝난 목표 */
interface Open { feedback?(feedback: unknown): void; resolve(result: unknown): void; reject(error: Error): void }

export namespace ActionService {
  export const SYMBOL = Symbol.for('ActionService');
  /** app: 받을 App "이름#id". 없으면 기준 ★. timeoutMs: 받아들였다는 답까지 */
  export type Options = Partial<Pick<ServiceService.Options, 'timeoutMs' | 'app'>>;
  export interface GoalOptions<Feedback = unknown> extends Options {
    /** 진행 상황이 올 때마다. 받아들였다는 답보다 먼저 올 수도 있다 */
    feedback?(feedback: Feedback): void;
  }
  export interface Goal<Result = unknown> {
    accepted: boolean;
    /** 취소할 때 쓴다 */
    goal_id: string;
    /** 왜 받아들이지 않았나 */
    error?: string;
    /** 끝나면. 안 됐으면 (받아들이지 않았어도) 까닭을 던진다. 연결이 끊겼으면 name 이 'Disconnected': 로봇은 계속 하고 있을 수 있다. 안 봐도 된다 */
    result: Promise<Result>;
  }
}

export interface ActionService {
  /** 목표를 보낸다. 답: 받아들였나 */
  sendGoal<Result = unknown, Feedback = unknown>(name: string, goal?: object, options?: ActionService.GoalOptions<Feedback>): Promise<ActionService.Goal<Result>>;
  /** 하던 것을 그만두게 한다 */
  cancelGoal<Response = unknown>(name: string, request?: object, options?: ActionService.Options): Promise<Response>;
  /** 대상 모두에게 */
  cancelTargets<Response = unknown>(name: string, request?: object): Promise<ServiceService.Answer<Response>[]>;
  /** 게이트웨이가 부르기를 하는 동안 알리는 것 (WebRpc::Notify). 돌려주는 것: 그만 듣기 */
  onFeedback<Feedback = unknown>(name: string, listener: (feedback: Feedback) => void): () => void;
}

export default (container: symbol): ConstructorType<ActionService> => {
  @Sim({ symbol: ActionService.SYMBOL, container })
  class ActionServiceImpl implements ActionService {
    private readonly feedbacks = new Map<string, Subject<unknown>>();
    private readonly goals = new Map<number, Open>();

    constructor(@Inject({ symbol: GatewayRepository.SYMBOL }) gateway: GatewayRepository, @Inject({ symbol: ServiceService.SYMBOL }) private readonly services: ServiceService, @Inject({ symbol: TargetService.SYMBOL }) private readonly targets: TargetService,
      @Inject({ symbol: CommandService.SYMBOL }) private readonly commands: CommandService) {
      gateway.texts.subscribe((text: Arrived) => {
        if (text.event) this.feedbacks.get(text.event)?.next(text.params ?? {});
        if (text.goal !== undefined) this.hear(text.goal, text);
      });
      gateway.closed.subscribe(() => {
        for (const goal of this.goals.values()) goal.reject(Object.assign(new Error('websocket closed'), { name: 'Disconnected' }));
        this.goals.clear();
      });
    }

    // ROS 2 처럼 목표와 취소는 부르고 답을 받는다. 진행과 결과는 그 뒤에 따로 온다
    async sendGoal<Result, Feedback>(name: string, goal: object = {}, { feedback, ...options }: ActionService.GoalOptions<Feedback> = {}): Promise<ActionService.Goal<Result>> {
      let id = 0, open!: Open;
      const result = new Promise<Result>((resolve, reject) => { open = { feedback: feedback as Open['feedback'], resolve: resolve as Open['resolve'], reject }; });
      result.catch(() => {});  // 결과를 안 보는 쪽도 있다
      try {
        const answer = await this.ask<Omit<ActionService.Goal, 'result'>>(name, goal, options, (number) => { this.goals.set(id = number, open); });
        if (!answer.accepted) this.hear(id, { ok: false, error: answer.error || 'goal rejected' });
        return { ...answer, result };
      } catch (error) {
        this.hear(id, { ok: false, error: (error as Error).message });
        throw error;
      }
    }

    cancelGoal<Response>(name: string, request: object = {}, options: ActionService.Options = {}) {
      this.targets.refuseWaiting();
      return this.ask<Response>(name, request, options);
    }
    cancelTargets<Response>(name: string, request?: object) {
      this.targets.refuseWaiting();
      return this.commands.callTargets<Response>(name, request, undefined, 'action');
    }

    onFeedback<Feedback>(name: string, listener: (feedback: Feedback) => void) {
      let feedbacks = this.feedbacks.get(name);
      if (!feedbacks) this.feedbacks.set(name, (feedbacks = new Subject()));
      const heard = feedbacks.subscribe((feedback) => listener(feedback as Feedback));
      return () => heard.unsubscribe();
    }

    private hear(id: number, { feedback, ok, result, error }: Arrived) {
      const goal = this.goals.get(id);
      if (!goal) return;
      if (ok === undefined) return void goal.feedback?.(feedback);
      this.goals.delete(id);
      if (ok) goal.resolve(result); else goal.reject(new Error(error));
    }

    private ask<Response>(name: string, request: object, { app, timeoutMs }: ActionService.Options, numbered?: (id: number) => void) {
      const send = () => this.services.call<Response>(name, request, { timeoutMs, line: 'action', app: app ?? this.targets.reference(), numbered });
      return app === undefined ? this.targets.whenChosen(send) : send();
    }
  }
  return ActionServiceImpl;
};
