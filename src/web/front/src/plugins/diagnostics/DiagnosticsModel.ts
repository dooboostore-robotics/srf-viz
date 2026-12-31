import type { AppDiagnostics, DiagnosticStatus } from '../../components/Diagnostics.ts';

const AGG_FRESH_MS = 5000;
const RAW_STALE_MS = 15000;
const DIAGNOSTIC_OFF = '진단을 꺼 두었다';  // the text of srf_engine::DIAGNOSTIC_OFF: switched off, or the node has ended — forget the entry

export interface DiagnosticArray { status?: DiagnosticStatus[] }

/**
 * App 마다 들은 진단. diagnostic_aggregator 가 돌면 diagnostics_agg (그룹 · stale 표시) 를, 없으면 diagnostics 를 이름별로 직접 모은 것을 준다.
 * App 이 여럿이면 같은 이름이 겹치니 낸 App ("이름#id", 이 App 안에서 낸 것은 '') 별로 따로 모은다
 */
export class DiagnosticsModel {
  private readonly raw = new Map<string, Map<string, { status: DiagnosticStatus; at: number }>>();  // origin → (name → { status, at })
  private readonly aggregated = new Map<string, { message: DiagnosticArray; at: number }>();
  private readonly toplevel = new Map<string, { status: DiagnosticStatus; at: number }>();

  /** 노드 · 드라이버마다 따로 오므로 status.name 별 최신 값을 합친다 */
  hear({ status: statuses = [] }: DiagnosticArray, origin: string) {
    const latest = this.raw.get(origin) ?? new Map<string, { status: DiagnosticStatus; at: number }>();
    this.raw.set(origin, latest);
    for (const status of statuses) {
      if (status.message === DIAGNOSTIC_OFF) latest.delete(status.name || '-');
      else latest.set(status.name || '-', { status, at: Date.now() });
    }
  }
  hearAggregated(message: DiagnosticArray, origin: string) { this.aggregated.set(origin, { message, at: Date.now() }); }
  hearToplevel(status: DiagnosticStatus, origin: string) { this.toplevel.set(origin, { status, at: Date.now() }); }

  /** 기준 ★ 인 App 의 것 (reference 가 '' 이면 모두, App 별로) */
  apps(reference: string, labelOf: (origin: string) => string): AppDiagnostics[] {
    const now = Date.now(), origins = [...new Set([...this.raw.keys(), ...this.aggregated.keys(), ...this.toplevel.keys()])].sort();
    return origins.filter((origin) => !reference || !origin || origin === reference).map((origin) => {
      const agg = this.aggregated.get(origin), top = this.toplevel.get(origin), fresh = agg && now - agg.at < AGG_FRESH_MS ? agg.message : undefined;
      return {
        origin, label: origin ? labelOf(origin) : '', level: top && now - top.at < AGG_FRESH_MS ? top.status.level : undefined,
        aggregated: Boolean(fresh), items: fresh ? this.grouped(fresh) : this.byName(origin, now),
      };
    });
  }

  /** "/<그룹>" 요약 다음에 "/<그룹>/<이름>" 항목들 */
  private grouped({ status: statuses = [] }: DiagnosticArray): AppDiagnostics['items'] {
    let group = '';
    return statuses.map((status) => {
      const inside = Boolean(group) && status.name.startsWith(group + '/');
      if (!inside) group = status.name;
      return { status, label: inside ? status.name.slice(group.length + 1) : status.name.replace(/^\//, ''), depth: inside ? 1 : 0 };
    });
  }
  private byName(origin: string, now: number): AppDiagnostics['items'] {
    return [...(this.raw.get(origin) ?? [])].sort(([a], [b]) => a.localeCompare(b))
      .map(([label, { status, at }]) => ({ status: now - at > RAW_STALE_MS ? { ...status, level: 3 } : status, label, depth: 0 }));
  }
}
