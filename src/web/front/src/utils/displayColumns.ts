// App 표 (components/ViewApps.ts) 의 열: 있는 표시만. 한 칸이 여러 표시를 같이 켜고 끈다
import { t, type Said } from './i18n.ts';

export interface DisplayColumn { label: Said; keys: string[] }

export function displayColumns(have: ReadonlySet<string>): DisplayColumn[] {
  return [
    { label: 'TF', keys: ['tf', 'axes'] },
    { label: t('srf-viz.common.scan'), keys: ['scan', 'scan_raw'] },
    { label: t('srf-viz.viewer.points'), keys: [...have].filter((key) => key.includes('points') && !key.startsWith('map')) },
    { label: t('srf-viz.viewer.model'), keys: ['robot', 'urdf_visual'] },
    { label: t('srf-viz.common.plan'), keys: ['path'] },
    { label: t('srf-viz.common.local_plan'), keys: ['local_plan'] },
    { label: t('srf-viz.common.trail'), keys: ['trail'] },
    { label: t('srf-viz.viewer.markers'), keys: ['map_markers', 'map_zones'] },  // srf-map 의 markers 플러그인
  ].map(({ label, keys }) => ({ label, keys: keys.filter((key) => have.has(key)) })).filter(({ keys }) => keys.length);
}
