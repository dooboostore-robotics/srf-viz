// App 의 값을 글로
import type { AppInfo } from './AppInfo.ts';

// 붙어 가는 서버들 · 중계의 거르기를 글로 (srf-engine 의 net::server_text · relay_filter_text 와 같은 꼴)
export const serversOf = (info: AppInfo) => (info.servers ?? []).filter((server) => server.connect).map((server) =>
  (server.name === server.address ? server.address : `${server.name} ${server.address}`) + (server.at && server.at !== server.address ? ` → ${server.at}` : '') +
  (server.fallback ? ` (${server.fallback.servers.join(', ')})` : '')).join(', ');
export const filterOf = ({ filter }: NonNullable<AppInfo['relay']>) => [...filter.apps, ...(filter.servers === true ? ['servers'] : filter.servers.map((name) => `server ${name}`))].join(', ');

export const human = (bytes: number) => {
  const units = ['B', 'K', 'M', 'G'];
  let value = Number(bytes) || 0, unit = 0;
  while (value >= 1024 && unit < units.length - 1) { value /= 1024; unit += 1; }
  return unit ? `${value.toFixed(1)}${units[unit]}` : `${Math.round(value)}${units[unit]}`;
};
export const ms = (value?: number) => (value === undefined || value < 0 ? 'rtt -' : value < 10 ? `${value.toFixed(1)}ms` : `${Math.round(value)}ms`);
