import type { AppDetail, Discovered } from './AppInfo.ts';

export type AppsHost = {
  onTopic(name: 'srf/apps', callback: (message: { data: string }) => void, options: SrfViz.TopicOptions): () => void;
  rpc(method: 'apps/discover', params: { seconds: number }, timeoutMs?: number, app?: string): Promise<Discovered | undefined>;
  rpc(method: 'apps/detail', params: { id: string }): Promise<AppDetail>;
  addSceneView(options: { mode: SceneMode }): SrfViz.View;
  setAppVisible(origin: string, on: boolean): void;
  setAppLinks(links: Map<string, { rtt_ms: number | undefined }>): void;
  targetsText(): string;
  isTarget(origin: string): boolean;
  setTarget(origin: string, on: boolean): void;
} & SrfViz.Host;
export type SceneMode = 'map' | '3d';
export const SCENES: SceneMode[] = ['map', '3d'];
