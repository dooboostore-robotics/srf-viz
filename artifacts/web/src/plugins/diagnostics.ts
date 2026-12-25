import type { Diagnostics, DiagnosticStatus, RobotDiagnostics } from '../components/Diagnostics.ts';
import { tr } from '../utils/i18n.ts';

// 진단 패널: 전체 상태(diagnostics_toplevel_state) + 항목 목록.
// diagnostic_aggregator 가 돌면 diagnostics_agg(그룹 · stale 표시)를, 없으면 diagnostics 를 이름별로 직접 모아 보여 준다.
// 항목을 누르면 값이 펼쳐진다 (노드면 발행 · 구독 · 서비스 · 액션 · 파라미터).
const AGG_FRESH_MS = 5000;
const RAW_STALE_MS = 15000;
const DIAGNOSTIC_OFF = '진단을 꺼 두었다';  // the text of srf_engine::DIAGNOSTIC_OFF: switched off, or the node has ended — forget the entry

// 화면의 host 가운데 여기서 쓰는 것
interface DiagnosticsHost {
  addPanel(title: string): HTMLElement;
  onTopic(name: 'diagnostics_toplevel_state', callback: (status: DiagnosticStatus, origin?: string) => void, options: { allOrigins: boolean }): unknown;
  onTopic(name: 'diagnostics' | 'diagnostics_agg', callback: (message: { status?: DiagnosticStatus[] }, origin?: string) => void, options: { allOrigins: boolean }): unknown;
  focusRobot?(): string;
  robotLabel?(origin: string): string;
}

export function init(host: DiagnosticsHost) {
  const body = host.addPanel(tr('Diagnostics'));  // 로봇 여럿: 다른 패널처럼 맨 위 "로봇" 에서 고른 로봇 것 (안 고르면 모두, 로봇별로 묶어)
  const view = document.createElement('srf-diagnostics') as Diagnostics;  // components/Diagnostics.ts
  body.append(view);

  // diagnostics 는 노드 · 드라이버마다 따로 오므로 status.name 별 최신 값을 합친다.
  // 로봇이 여럿이면 같은 이름이 겹치니 낸 App ("이름#id", 이 App 안에서 낸 것은 '') 별로 따로 모은다
  const raw = new Map<string, Map<string, { status: DiagnosticStatus; at: number }>>();          // origin → (name → { status, at })
  const aggregated = new Map<string, { message: { status?: DiagnosticStatus[] }; at: number }>();   // origin → { message, at }
  const toplevel = new Map<string, { status: DiagnosticStatus; at: number }>();     // origin → { status, at }

  window.addEventListener('robot-focus', () => render());  // 고른 로봇이 바뀌면 바로 다시 그린다
  function render() {
    const now = Date.now();
    const focus = host.focusRobot?.() || '';
    const origins = [...new Set([...raw.keys(), ...aggregated.keys(), ...toplevel.keys()])].sort().filter((origin) => !focus || !origin || origin === focus);
    view.show(origins.map((origin) => {
      const agg = aggregated.get(origin), top = toplevel.get(origin), items: RobotDiagnostics['items'] = [];
      const fresh = agg && now - agg.at < AGG_FRESH_MS ? agg : undefined;
      if (fresh) {
        // "/<그룹>" 요약 다음에 "/<그룹>/<이름>" 항목들
        let group = '';
        for (const status of fresh.message.status || []) {
          const inside = group && status.name.startsWith(group + '/');
          if (!inside) group = status.name;
          items.push({ status, label: inside ? status.name.slice(group.length + 1) : status.name.replace(/^\//, ''), depth: inside ? 1 : 0 });
        }
      } else {
        for (const [label, entry] of [...(raw.get(origin) ?? [])].sort(([a], [b]) => a.localeCompare(b))) {
          items.push({ status: now - entry.at > RAW_STALE_MS ? { ...entry.status, level: 3 } : entry.status, label, depth: 0 });
        }
      }
      return { origin, label: origin ? host.robotLabel?.(origin) || origin : '', level: top && now - top.at < AGG_FRESH_MS ? top.status.level : undefined, aggregated: Boolean(fresh), items };
    }));
  }

  host.onTopic('diagnostics', (message, origin = '') => {
    const latest = raw.get(origin) ?? new Map<string, { status: DiagnosticStatus; at: number }>();
    raw.set(origin, latest);
    for (const status of message.status || []) {
      if (status.message === DIAGNOSTIC_OFF) latest.delete(status.name || '-');
      else latest.set(status.name || '-', { status, at: Date.now() });
    }
  }, { allOrigins: true });  // 보는 로봇과 상관없이 모든 로봇의 진단
  host.onTopic('diagnostics_agg', (message, origin = '') => {
    aggregated.set(origin, { message, at: Date.now() });
  }, { allOrigins: true });
  host.onTopic('diagnostics_toplevel_state', (status, origin = '') => {
    toplevel.set(origin, { status, at: Date.now() });
  }, { allOrigins: true });

  // 메시지마다 다시 그리면 펼친 항목을 누르기 어렵다 → 1초마다
  setInterval(render, 1000);
  render();
}
