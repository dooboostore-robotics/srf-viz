import { tr } from '../i18n.js';
import { element } from './util.js';

// 진단 패널: 전체 상태(diagnostics_toplevel_state) + 항목 목록.
// diagnostic_aggregator 가 돌면 diagnostics_agg(그룹 · stale 표시)를, 없으면 diagnostics 를 이름별로 직접 모아 보여 준다.
// 항목을 누르면 값이 펼쳐진다 (노드면 발행 · 구독 · 서비스 · 액션 · 파라미터).
const LEVELS = ['OK', 'WARN', 'ERROR', 'STALE'];
const AGG_FRESH_MS = 5000;
const RAW_STALE_MS = 15000;
const DIAGNOSTIC_OFF = '진단을 꺼 두었다';  // the text of srf_engine::DIAGNOSTIC_OFF: switched off, or the node has ended — forget the entry

const levelColor = (level) =>
  level >= 3 ? 'var(--muted)' : level === 2 ? 'var(--bad)' : level === 1 ? 'var(--warn)' : 'var(--accent)';

export function init(host) {
  const body = host.addPanel(tr('Diagnostics'));  // 로봇 여럿: 다른 패널처럼 맨 위 "로봇" 에서 고른 로봇 것 (안 고르면 모두, 로봇별로 묶어)
  const summary = element('div', 'diag-summary');
  const list = element('div');
  body.append(summary, list);

  // diagnostics 는 노드 · 드라이버마다 따로 오므로 status.name 별 최신 값을 합친다.
  // 로봇이 여럿이면 같은 이름이 겹치니 낸 App ("이름#id", 이 App 안에서 낸 것은 '') 별로 따로 모은다
  const raw = new Map();          // origin → (name → { status, at })
  const aggregated = new Map();   // origin → { message, at }
  const toplevel = new Map();     // origin → { status, at }
  const open = new Set();  // 다시 그려도 펼친 항목은 그대로

  function item(status, label, depth, key = status.name || label) {
    const details = element('details', 'diag');
    details.style.marginLeft = depth ? '14px' : '0';
    details.open = open.has(key);
    details.addEventListener('toggle', () => (details.open ? open.add(key) : open.delete(key)));
    const title = element('summary', 'name', `${label} [${LEVELS[status.level] ?? status.level}]`);
    title.style.color = levelColor(status.level);
    details.append(title, element('div', 'msg', status.message || '-'));
    if (status.hardware_id) details.append(element('div', 'kv', `hardware_id: ${status.hardware_id}`));
    for (const entry of status.values || []) {
      details.append(element('div', 'kv', `${entry.key} = ${entry.value}`));
    }
    return details;
  }

  window.addEventListener('robot-focus', () => render());  // 고른 로봇이 바뀌면 바로 다시 그린다
  function render() {
    const now = Date.now();
    const focus = host.focusRobot?.() || '';
    const origins = [...new Set([...raw.keys(), ...aggregated.keys(), ...toplevel.keys()])].sort().filter((origin) => !focus || !origin || origin === focus);
    const parts = [];
    list.replaceChildren();
    for (const origin of origins) {
      const prefix = origin ? `${origin} ` : '';
      const agg = aggregated.get(origin);
      const useAgg = agg && now - agg.at < AGG_FRESH_MS;
      const top = toplevel.get(origin);
      const name = origin ? host.robotLabel?.(origin) || origin : '';
      parts.push(`${name || tr('Overall')}: ${top && now - top.at < AGG_FRESH_MS ? LEVELS[top.status.level] ?? top.status.level : tr('no state')} (${useAgg ? 'agg' : tr('collected here')})`);
      if (origin) list.append(element('div', 'muted', host.robotLabel(origin)));  // 로봇 구분 머리글: 이름#id
      if (useAgg) {
        // "/<그룹>" 요약 다음에 "/<그룹>/<이름>" 항목들
        let group = '';
        for (const status of agg.message.status || []) {
          if (group && status.name.startsWith(group + '/')) {
            list.append(item(status, status.name.slice(group.length + 1), 1, prefix + status.name));
          } else {
            group = status.name;
            list.append(item(status, status.name.replace(/^\//, ''), 0, prefix + status.name));
          }
        }
      } else {
        const ordered = [...(raw.get(origin) || new Map()).entries()].sort(([a], [b]) => a.localeCompare(b));
        for (const [name, entry] of ordered) {
          const status = now - entry.at > RAW_STALE_MS ? { ...entry.status, level: 3 } : entry.status;
          list.append(item(status, name, 0, prefix + name));
        }
      }
    }
    const worst = [...toplevel.values()].filter((entry) => now - entry.at < AGG_FRESH_MS).reduce((level, entry) => Math.max(level, entry.status.level), -1);
    summary.textContent = parts.length ? parts.join(' · ') : tr('No diagnostics');
    summary.style.color = worst < 0 ? 'var(--muted)' : levelColor(worst);
    if (!list.children.length) list.append(element('div', 'muted', tr('No diagnostics')));
  }

  host.onTopic('diagnostics', (message, origin = '') => {
    if (!raw.has(origin)) raw.set(origin, new Map());
    for (const status of message.status || []) {
      if (status.message === DIAGNOSTIC_OFF) raw.get(origin).delete(status.name || '-');
      else raw.get(origin).set(status.name || '-', { status, at: Date.now() });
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
