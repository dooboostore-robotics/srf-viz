// host 의 토픽 · 서비스 · 파라미터: 듣고, 내고, 부른다. 플러그인의 이름으로 하는 것 (subscribe · registerTopic) 은 PluginHost 에
import { Inject, Sim } from '@dooboostore/simple-boot';
import { Writer } from '../messages/index.ts';
import { GatewayRepository } from '../repositories/GatewayRepository.ts';
import { ActionService } from '../services/ActionService.ts';
import { AppService } from '../services/AppService.ts';
import { CommandService } from '../services/CommandService.ts';
import { DrawingService } from '../services/DrawingService.ts';
import { TopicCatalogService } from '../services/TopicCatalogService.ts';
import { TopicService } from '../services/TopicService.ts';

export namespace HostTopics {
  export const SYMBOL = Symbol.for('HostTopics');
}
export type HostTopics = InstanceType<ReturnType<typeof hostTopics>>;

export default function hostTopics(container: symbol) {
  @Sim({ symbol: HostTopics.SYMBOL, container })
  class HostTopicsImpl {
    constructor(@Inject({ symbol: TopicService.SYMBOL }) readonly topics: TopicService, @Inject({ symbol: TopicCatalogService.SYMBOL }) readonly catalog: TopicCatalogService, @Inject({ symbol: DrawingService.SYMBOL }) readonly drawing: DrawingService,
      @Inject({ symbol: CommandService.SYMBOL }) readonly commands: CommandService, @Inject({ symbol: ActionService.SYMBOL }) readonly actions: ActionService, @Inject({ symbol: AppService.SYMBOL }) readonly apps: AppService,
      @Inject({ symbol: GatewayRepository.SYMBOL }) readonly gateway: GatewayRepository) {}

    face() {
      const { topics, catalog, drawing, commands, actions, apps, gateway } = this;
      return {
        /** 연결이 끊겨 모든 App 의 값이 비워졌다 */
        cleared: apps.cleared,
        /** 마지막으로 온 값: 그리는 중이면 그 App 의, 아니면 기준 ★ 의 것 */
        latest: (name: string) => drawing.state().latest.get(name),
        /** 게이트웨이가 아는 그대로: 종류 · qos · 누가 쓰나 · 받고 있나 */
        topicInfo: (name: string) => catalog.get(name),
        receivingText: (name: string, origin?: string) => topics.receivingText(name, origin),
        /** 로봇에게서 그 토픽을 받을지. 주소에 남는다 */
        receiveTopic: (name: string, on: boolean) => catalog.subscribe(name, on),
        refreshTopics: () => catalog.refresh(),
        /** 액션의 목표: 기준 ★ 에게, options.app 을 주면 그 App 에게. 진행은 options.feedback, 끝은 돌려주는 것의 result */
        sendGoal: <Result = unknown, Feedback = unknown>(name: string, goal?: object, options?: ActionService.GoalOptions<Feedback>) => actions.sendGoal<Result, Feedback>(name, goal, options),
        cancelGoal: <Response = unknown>(name: string, request?: object, options?: ActionService.Options) => actions.cancelGoal<Response>(name, request, options),
        /** 대상 모두에게 */
        cancelGoalToTargets: <Response = unknown>(name: string, request?: object) => actions.cancelGoalToTargets<Response>(name, request),
        publish: (name: string, kind: number, payload: Iterable<number>, options?: TopicService.PublishOptions) => commands.publish(name, kind, payload, options),
        publishString: (name: string, text: string, options?: TopicService.PublishOptions) => commands.publishString(name, text, options),
        publishJointState: (name: string, names: string[], positions: number[]) => commands.publishJointState(name, names, positions),
        /** 아직 못 나간 바이트 (Infinity = 연결이 없다): 카메라처럼 잇달아 내는 것은 이것이 쌓이면 거른다 */
        bufferedAmount: () => gateway.bufferedAmount(),
        Writer,
        /** 기준 ★ 에게, app 을 주면 그 App 에게 (예: 다른 App 의 저장된 지도 읽기) */
        callService: (name: string, request?: object, options?: ActionService.Options) => commands.callService(name, request, options),
        getParameters: (node: string, names: string[]) => commands.callService<{ values?: Record<string, unknown> }>('params/get', { node, names }),
        setParameters: (node: string, parameters: Record<string, unknown>) => commands.callService<{ results?: SrfViz.ParameterResult[] }>('params/set', { node, parameters }),
        /** { descriptors: { 이름: { type, read_only, description } } } */
        describeParameters: (node: string, names: string[]) => commands.callService('params/describe', { node, names }),
      };
    }
  }
  return HostTopicsImpl;
}
