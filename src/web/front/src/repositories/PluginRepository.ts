// 플러그인 파일: 어떤 것이 있나 (/plugins.json, 게이트웨이가 등록해 둔 것) 와 그 js
import { Sim } from '@dooboostore/simple-boot';
import type { ConstructorType } from '@dooboostore/core';

export namespace PluginRepository {
  export const SYMBOL = Symbol.for('PluginRepository');
  /** /plugins.json 의 한 줄. module: 그 js 의 주소 */
  export interface Entry { name: string; title?: string; module: string; options?: Record<string, unknown> }
  export type Factory = (host: SrfViz.Host, entry: Entry) => SrfViz.PluginDefinition | Promise<SrfViz.PluginDefinition>;
  type Init = (host: SrfViz.Host, entry: Entry) => unknown;
  /** js 가 export 한 것: default 에 플러그인의 이름마다 하나씩. init · plugins 는 옮기는 중인 플러그인의 것 (모두 옮기면 없앤다) */
  export interface Module { default?: Record<string, Factory>; init?: Init; plugins?: Record<string, Init> }
}

export interface PluginRepository {
  list(): Promise<PluginRepository.Entry[]>;
  load(entry: PluginRepository.Entry): Promise<PluginRepository.Module>;
}

export default (container: symbol): ConstructorType<PluginRepository> => {
  @Sim({ symbol: PluginRepository.SYMBOL, container })
  class PluginRepositoryImpl implements PluginRepository {
    async list() { return (await fetch('/plugins.json', { cache: 'no-store' })).json(); }
    load({ module }: PluginRepository.Entry) { return import(module); }
  }
  return PluginRepositoryImpl;
};
