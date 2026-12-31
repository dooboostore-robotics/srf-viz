// 게이트웨이가 정한 처음 화면 (/builtin_views.json): 2D · 3D. 없으면 플러그인이 만든다 (App 여럿을 보는 뷰어: plugins/apps)
import { Sim } from '@dooboostore/simple-boot';
import type { ConstructorType } from '@dooboostore/core';
import type { View } from '../models/View.ts';

export namespace ViewRepository {
  export const SYMBOL = Symbol.for('ViewRepository');
}

export interface ViewRepository {
  builtin(): Promise<View.Scene[]>;
}

export default (container: symbol): ConstructorType<ViewRepository> => {
  @Sim({ symbol: ViewRepository.SYMBOL, container })
  class ViewRepositoryImpl implements ViewRepository {
    async builtin(): Promise<View.Scene[]> { return fetch('/builtin_views.json', { cache: 'no-store' }).then((response) => response.json()).catch(() => ['map', '3d']); }
  }
  return ViewRepositoryImpl;
};
