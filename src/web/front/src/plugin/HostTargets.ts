// host 의 App 들: 누가 붙어 있나, 누가 대상 · 기준 ★ 인가. 고르는 곳은 헤더 하나다, 패널이 따로 고르지 않는다
import { Inject, Sim } from '@dooboostore/simple-boot';
import type { App } from '../models/App.ts';
import { AppService } from '../services/AppService.ts';
import { CommandService } from '../services/CommandService.ts';
import { NoticeService } from '../services/NoticeService.ts';
import { TargetService } from '../services/TargetService.ts';
import { TopicService } from '../services/TopicService.ts';
import { t, type Said } from '../utils/i18n.ts';

export namespace HostTargets {
  export const SYMBOL = Symbol.for('HostTargets');
}
export type HostTargets = InstanceType<ReturnType<typeof hostTargets>>;

export default function hostTargets(container: symbol) {
  @Sim({ symbol: HostTargets.SYMBOL, container })
  class HostTargetsImpl {
    constructor(@Inject({ symbol: AppService.SYMBOL }) readonly apps: AppService, @Inject({ symbol: TargetService.SYMBOL }) readonly targets: TargetService, @Inject({ symbol: TopicService.SYMBOL }) readonly topics: TopicService,
      @Inject({ symbol: CommandService.SYMBOL }) readonly commands: CommandService, @Inject({ symbol: NoticeService.SYMBOL }) readonly notices: NoticeService) {}

    face() {
      const { apps, targets, topics, commands, notices } = this;
      return {
        /** 붙은 App 들. 이름이 같아도 id 로 가른다 */
        apps: () => apps.all().map(({ origin, name, id, visible }: App) => ({ origin, name, id, visible, label: apps.label(origin) })),
        appLabel: (origin: string) => apps.label(origin),
        /** 그 App 을 2D · 3D 에 그리나: 왼쪽 App 의 체크와 같은 값, 주소에 남는다 */
        setAppVisible: (origin: string, on: boolean) => { const app = apps.get(origin); if (app) apps.setVisible(app, !!on); },
        /** App 마다 왕복 시간을 쟀다 (Apps 플러그인) */
        setAppLinks: (links: Parameters<AppService['measured']>[0]) => apps.measured(links),
        /** 대상들의 꼬리표 "이름#id" */
        targets: () => targets.origins(),
        isTarget: (origin: string) => targets.origins().includes(origin),
        setTarget: (origin: string, on: boolean) => targets.set(origin, on),
        selectAllTargets: () => targets.all(),
        selectNoTargets: () => targets.none(),
        targetsText: () => targets.text(),
        targetChanges: targets.changes,
        reference: () => targets.reference(),
        /** 대상이 아니면 대상에도 */
        setReference: (origin?: string) => targets.setReference(origin),
        references: topics.references,
        callServiceToTargets: <Response = unknown>(name: string, request?: object, options?: CommandService.EachOptions) => commands.callServiceToTargets<Response>(name, request, options),
        noteReferenceOnly: (what: Said) => { if (targets.origins().length > 1) notices.show(t('srf-viz.viewer.only_reference', what, apps.label(targets.reference())), 4000, true); },
      };
    }
  }
  return HostTargetsImpl;
}
