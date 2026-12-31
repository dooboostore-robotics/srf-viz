import type { Diagnostics, DiagnosticStatus } from '../../components/Diagnostics.ts';
import { t } from '../../utils/i18n.ts';
import { DiagnosticsModel, type DiagnosticArray } from './DiagnosticsModel.ts';

export type DiagnosticsHost = {
  subscribe(name: 'diagnostics_toplevel_state', callback: (status: DiagnosticStatus, origin?: string) => void, options: SrfViz.TopicOptions): () => void;
  subscribe(name: 'diagnostics' | 'diagnostics_agg', callback: (message: DiagnosticArray, origin?: string) => void, options: SrfViz.TopicOptions): () => void;
} & SrfViz.Host;

/** 진단 칸: 전체 상태 (diagnostics_toplevel_state) 와 항목 목록. 항목을 누르면 값이 펼쳐진다 (노드면 발행 · 구독 · 서비스 · 액션 · 파라미터) */
export class DiagnosticsPlugin implements SrfViz.PluginDefinition {
  private readonly model = new DiagnosticsModel();
  private view: Diagnostics | null = null;  // 보이는 동안만
  private timer = 0;

  readonly menu: SrfViz.PluginMenu<Diagnostics> = {
    title: t('srf-viz.common.diagnostics'),
    factory: ({ window }) => window.document.createElement('srf-viz-diagnostics'),  // components/Diagnostics.ts
    connected: ({ window }, view) => {
      this.view = view;
      this.timer = window.setInterval(() => this.draw(), 1000);  // 메시지마다 다시 그리면 펼친 항목을 누르기 어렵다
      this.draw();
    },
    disconnected: ({ window }) => {
      window.clearInterval(this.timer);
      this.view = null;
    },
  };

  constructor(private readonly host: DiagnosticsHost) {
    const everyApp = { allOrigins: true };  // 보는 App 과 상관없이
    host.subscribe('diagnostics', (message, origin = '') => this.model.hear(message, origin), everyApp);
    host.subscribe('diagnostics_agg', (message, origin = '') => this.model.hearAggregated(message, origin), everyApp);
    host.subscribe('diagnostics_toplevel_state', (status, origin = '') => this.model.hearToplevel(status, origin), everyApp);
    host.references.subscribe(() => this.draw());
  }

  private draw() { this.view?.show(this.model.apps(this.host.reference(), (origin) => this.host.appLabel(origin))); }
}
