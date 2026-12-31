import type { AppDetail, Discovered } from './AppInfo.ts';

export type AppsHost = {
  subscribe(name: 'srf/apps', callback: (message: { data: string }) => void, options: SrfViz.TopicOptions): () => void;
  callService(name: 'apps/discover', request: { seconds: number }, options?: SrfViz.CallOptions): Promise<Discovered | undefined>;
  callService(name: 'apps/detail', request: { id: string }): Promise<AppDetail>;
  addSceneView(options: { mode: SceneMode }): SrfViz.View;
  setAppVisible(origin: string, on: boolean): void;
  setAppLinks(links: Map<string, { rtt_ms: number | undefined }>): void;
  targetsText(): string;
  isTarget(origin: string): boolean;
  setTarget(origin: string, on: boolean): void;
} & SrfViz.Host;
export type SceneMode = 'map' | '3d';
export const SCENES: SceneMode[] = ['map', '3d'];
