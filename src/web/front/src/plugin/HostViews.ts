// host 의 가운데 화면들 (탭) 과 그 둘레: 안내 줄, 아래 양쪽의 상자
import { Inject, Sim } from '@dooboostore/simple-boot';
import type { View } from '../models/View.ts';
import { DrawnAppService } from '../services/DrawnAppService.ts';
import { ViewService } from '../services/ViewService.ts';
import { t, type Said } from '../utils/i18n.ts';

export namespace HostViews {
  export const SYMBOL = Symbol.for('HostViews');
}
export type HostViews = InstanceType<ReturnType<typeof hostViews>>;

export default function hostViews(container: symbol) {
  @Sim({ symbol: HostViews.SYMBOL, container })
  class HostViewsImpl {
    constructor(@Inject({ symbol: ViewService.SYMBOL }) readonly shown: ViewService, @Inject({ symbol: DrawnAppService.SYMBOL }) readonly drawn: DrawnAppService) {}

    face() {
      const { shown, drawn } = this;
      return {
        /**
         * apps: 'scene' = App 들을 겹쳐 그린다 (2D · 3D 처럼 App 표가 뜬다) · 'target' (기본) = 기준 ★ 의 것 · 'none' = App 목록 자체를 보이는 탭
         * closable (기본 true): 닫으면 탭만 숨고 "+ ▾" 에서 다시 연다. open: false = 처음엔 닫힌 채. 열림 · 닫힘은 주소에 남는다 (이름 key, 기본 id)
         * tools: true = 2D · 3D 의 도구 줄 · [{ key, label }] = 이 화면만의 도구 줄
         */
        addView: (options: SrfViz.ViewOptions) => shown.add(options),
        /** 2D (map) · 3D 가 저절로 없는 App 이 그 화면을 둔다. 그리는 App = 헤더에서 고른 대상 */
        addSceneView: ({ mode, title, closable, open }: { mode: View.Scene; title?: Said; closable?: boolean; open?: boolean }) =>
          shown.add({ id: `${mode}@*`, title: title || t(mode === '3d' ? 'srf-viz.viewer.3d_map' : 'srf-viz.common.2d_map'), closable, open, tools: true, scene: mode }),
        removeView: (id: string) => shown.remove(id),
        /** 2D 는 'map', 3D 는 '3d' */
        view: (id: string) => shown.get(id) ?? null,
        views: () => shown.all(),
        /** 2D · 3D 의 안내 줄 끝에 (예: 텔레옵의 'WASD teleop') */
        addHint: (text: Said) => shown.addHint(text),
        /** 2D · 3D 의 오른쪽 아래에: 모든 App 에 같은 설정 (지도 고르기). App 이 붙어 있을 때만 보인다. '3d' = 3D 의 점 크기 줄에, 늘 보인다 */
        addSceneControl: (element: HTMLElement, scene?: '3d') => shown.addControl(element, scene),
        /** App 표의 이름 밑에 적을 것 */
        setViewAppExtra: (noteOf: DrawnAppService['noteOf']) => { drawn.noteOf = noteOf; },
      };
    }
  }
  return HostViewsImpl;
}
