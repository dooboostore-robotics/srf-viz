// 모든 플러그인에게 같은 host: 다섯 몫 (HostTopics · HostTargets · HostViews · HostScene · HostRobot) 과 화면 자체. 플러그인마다 다른 것은 PluginHost, 다른 플러그인 찾기는 PluginService 가 더한다
import { Inject, Sim } from '@dooboostore/simple-boot';
import { Router } from '@dooboostore/core-web';
import type { SwcAppInterface } from '@dooboostore/simple-web-component';
import { NoticeService } from '../services/NoticeService.ts';
import { say, type Said } from '../utils/i18n.ts';
import { HostRobot } from './HostRobot.ts';
import { HostScene } from './HostScene.ts';
import { HostTargets } from './HostTargets.ts';
import { HostTopics } from './HostTopics.ts';
import { HostViews } from './HostViews.ts';

export namespace HostPage {
  export const SYMBOL = Symbol.for('HostPage');
}
export type HostPage = InstanceType<ReturnType<typeof hostPage>>;

export default function hostPage(container: symbol) {
  @Sim({ symbol: HostPage.SYMBOL, container })
  class HostPageImpl {
    constructor(@Inject({ type: Router }) readonly router: Router, @Inject({ symbol: NoticeService.SYMBOL }) readonly notices: NoticeService, @Inject({ symbol: HostTopics.SYMBOL }) readonly topics: HostTopics,
      @Inject({ symbol: HostTargets.SYMBOL }) readonly targets: HostTargets, @Inject({ symbol: HostViews.SYMBOL }) readonly views: HostViews, @Inject({ symbol: HostScene.SYMBOL }) readonly scene: HostScene, @Inject({ symbol: HostRobot.SYMBOL }) readonly robot: HostRobot) {}

    face() {
      const { router, notices, topics, targets, views, scene, robot } = this;
      return {
        window,
        /** 페이지 (SWC 의 App): 언어가 바뀌면 app.observeMessage('viz:lang-changed') 로 안다. t() · say() 로 적은 글은 저절로 바뀐다 */
        app: document.querySelector<HTMLElement & SwcAppInterface>('#app')!,
        /** 화면에서 고른 것은 주소에: router.getSearchParams().getAll(이름) · router.replaceUpsertSearchParam({ 이름: 값들 }), [] = 기본값 */
        router,
        toast: (text: Said, ms?: number, ok?: boolean) => notices.show(text, ms, ok),
        addRow: (parent: HTMLElement, left: Said, right?: Said) => this.addRow(parent, left, right),
        ...topics.face(), ...targets.face(), ...views.face(), ...scene.face(), ...robot.face(),
      };
    }

    /** 패널의 한 줄 [이름][값]. 돌려주는 것: 값의 칸 */
    private addRow(parent: HTMLElement, left: Said, right?: Said) {
      const row = document.createElement('div'), value = document.createElement('div');
      row.className = 'field';
      value.className = 'value';
      if (right !== undefined) say(value, right);
      row.append(say(document.createElement('label'), left), value);
      parent.append(row);
      return value;
    }
  }
  return HostPageImpl;
}
