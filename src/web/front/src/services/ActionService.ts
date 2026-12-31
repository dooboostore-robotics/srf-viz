// 액션: 오래 걸리는 일을 시키고 (목표), 그동안 어디까지 왔는지 듣고 (진행), 그만두게 한다 (취소)
import { Inject, Sim } from '@dooboostore/simple-boot';
import type { ConstructorType } from '@dooboostore/core';
import { onEvent } from '../utils/gateway.ts';
import { ServiceService } from './ServiceService.ts';

export namespace ActionService {
  export const SYMBOL = Symbol.for('ActionService');
  export type Goal = ServiceService.Params;
  export type Options = ServiceService.Options;
}

export interface ActionService {
  /** 목표를 보낸다. 답: 받아들였나 (accepted), 그 목표의 번호 (goal_id) */
  sendGoal(name: string, goal?: ActionService.Goal, options?: ActionService.Options): Promise<any>;
  /** 하던 것을 그만두게 한다 */
  cancelGoal(name: string, params?: ActionService.Goal, options?: ActionService.Options): Promise<any>;
  /** 진행 상황이 올 때마다. 돌려주는 것: 그만 듣기 */
  onFeedback(name: string, listener: (feedback: any) => void): () => void;
}

export default (container: symbol): ConstructorType<ActionService> => {
  @Sim({ symbol: ActionService.SYMBOL, container })
  class ActionServiceImpl implements ActionService {
    constructor(@Inject({ symbol: ServiceService.SYMBOL }) private readonly services: ServiceService) {}

    // ROS 2 처럼 목표와 취소는 서비스, 진행은 토픽으로 오간다
    sendGoal(name: string, goal?: ActionService.Goal, options?: ActionService.Options) { return this.services.call(name, goal, options); }
    cancelGoal(name: string, params?: ActionService.Goal, options?: ActionService.Options) { return this.services.call(name, params, options); }

    onFeedback(name: string, listener: (feedback: any) => void) { return onEvent(name, listener); }
  }
  return ActionServiceImpl;
};
