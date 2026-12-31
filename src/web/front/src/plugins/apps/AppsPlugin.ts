import { t } from '../../utils/i18n.ts';
import { originOf } from './AppInfo.ts';
import { SCENES, type AppsHost } from './AppsHost.ts';
import { AppsModel } from './AppsModel.ts';
import { AppsController } from './AppsController.ts';
import defineApps, { type AppsView } from './AppsView.ts';

/** Apps 탭: srf/apps 를 낸 모든 App (srf 의 모든 것은 App 이다). 탭을 안 보는 동안에도 듣고, 머리 줄 대상 고르기의 왕복 시간을 채운다 */
export class AppsPlugin implements SrfViz.PluginDefinition {
  private readonly model = new AppsModel();
  private readonly controller: AppsController;

  readonly main: SrfViz.PluginMain<AppsView> = {
    title: t('srf-viz.common.apps'),
    apps: 'none',  // 모든 App 을 함께 본다
    factory: ({ window }) => Object.assign(window.document.createElement(defineApps(window)) as AppsView, { page: this.controller }),
    connected: (_, view) => this.controller.start(view),
    disconnected: () => this.controller.stop(),
  };

  constructor(private readonly host: AppsHost) {
    this.controller = new AppsController(host, this.model);
    host.subscribe('srf/apps', ({ data }) => {
      try {
        const info = JSON.parse(data);
        if (info?.id) this.model.hear(info);
      } catch { /* 깨진 메시지는 건너뛴다 */ }
    }, { allOrigins: true });  // 앱마다 자기 것을 낸다 — 보는 App 과 상관없이 다 받는다
    host.window.setInterval(() => this.refresh(), 1000);
  }

  /** 코어 2D · 3D 가 없으면 (App 이 여럿 붙는 ws) "2D 맵" · "3D 맵" 하나씩 — 헤더에서 고른 대상들을 그린다 (App 마다 따로 여는 뷰는 없다) */
  placed() {
    if (!this.host.view('map')) for (const mode of SCENES) this.host.addSceneView({ mode });
  }

  private refresh() {
    this.model.forget();
    const known = new Set(this.host.apps().map(({ origin }) => origin));
    this.host.setAppLinks(this.model.shortestTrips((info) => known.has(originOf(info))));
  }
}
