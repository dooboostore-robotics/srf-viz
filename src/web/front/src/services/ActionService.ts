// 액션: 오래 걸리는 일을 시키고 (목표), 그동안 어디까지 왔는지 듣고 (진행), 그만두게 한다 (취소)
import { Inject, Sim } from '@dooboostore/simple-boot';
import { Subject, type ConstructorType } from '@dooboostore/core';
import { GatewayRepository } from '../repositories/GatewayRepository.ts';
import { ServiceService } from './ServiceService.ts';
import { TargetService } from './TargetService.ts';

export namespace ActionService {
  export const SYMBOL = Symbol.for('ActionService');
  /** app: 받을 App "이름#id". 없으면 기준 ★ */
  export type Options = Partial<Omit<ServiceService.Options, 'line'>>;
  export interface Accepted {
    accepted: boolean;
    goal_id: string;
    error?: string;
  }
}

export interface ActionService {
  /** 목표를 보낸다. 답: 받아들였나, 그 목표의 번호 */
  sendGoal<Goal extends object = object>(name: string, goal?: Goal, options?: ActionService.Options): Promise<ActionService.Accepted>;
  /** 하던 것을 그만두게 한다 */
  cancelGoal<Response = unknown, Request extends object = object>(name: string, request?: Request, options?: ActionService.Options): Promise<Response>;
  /** 진행 상황이 올 때마다. 돌려주는 것: 그만 듣기 */
  onFeedback<Feedback = unknown>(name: string, listener: (feedback: Feedback) => void): () => void;
}

export default (container: symbol): ConstructorType<ActionService> => {
  @Sim({ symbol: ActionService.SYMBOL, container })
  class ActionServiceImpl implements ActionService {
    private readonly feedbacks = new Map<string, Subject<unknown>>();

    constructor(@Inject({ symbol: GatewayRepository.SYMBOL }) gateway: GatewayRepository, @Inject({ symbol: ServiceService.SYMBOL }) private readonly services: ServiceService, @Inject({ symbol: TargetService.SYMBOL }) private readonly targets: TargetService) {
      gateway.texts.subscribe(({ event, params = {} }: GatewayRepository.Text & { params?: unknown }) => { if (event) this.feedbacks.get(event)?.next(params); });
    }

    // ROS 2 처럼 목표와 취소는 서비스, 진행은 토픽으로 오간다
    sendGoal(name: string, goal: object = {}, options?: ActionService.Options) { return this.ask<ActionService.Accepted>(name, goal, options); }
    cancelGoal<Response>(name: string, request: object = {}, options?: ActionService.Options) { return this.ask<Response>(name, request, options); }

    onFeedback<Feedback>(name: string, listener: (feedback: Feedback) => void) {
      let feedbacks = this.feedbacks.get(name);
      if (!feedbacks) this.feedbacks.set(name, (feedbacks = new Subject()));
      const heard = feedbacks.subscribe((feedback) => listener(feedback as Feedback));
      return () => heard.unsubscribe();
    }

    private ask<Response>(name: string, request: object, options?: ActionService.Options) {
      const send = () => this.services.call<Response>(name, request, { ...options, line: 'action', app: options?.app ?? this.targets.reference() });
      return options?.app === undefined ? this.targets.whenChosen(send) : send();
    }
  }
  return ActionServiceImpl;
};
