// 지금 어느 App 의 것으로 그리나. 2D · 3D 는 App 마다 한 번씩 같은 표시를 부르고, 표시는 여기서 그 App 의 값을 본다
import { Inject, Sim } from '@dooboostore/simple-boot';
import type { ConstructorType } from '@dooboostore/core';
import type { App } from '../models/App.ts';
import type { AppState } from '../models/AppState.ts';
import { AppService } from './AppService.ts';
import { TargetService } from './TargetService.ts';

export namespace DrawingService {
  export const SYMBOL = Symbol.for('DrawingService');
}

export interface DrawingService {
  /** 지금 그리는 App. null = 그리는 중이 아니다 */
  app(): App | null;
  /** 그리는 App 의 것. 그리는 중이 아니면 기준 ★ 의 것, 기준이 없으면 모든 App 을 합친 것 */
  state(): AppState;
  /** 그 App 의 것으로 부른다. null = 지금 그대로 */
  withApp<Result>(app: App | null, run: () => Result): Result;
}

export default (container: symbol): ConstructorType<DrawingService> => {
  @Sim({ symbol: DrawingService.SYMBOL, container })
  class DrawingServiceImpl implements DrawingService {
    private drawing: App | null = null;

    constructor(@Inject({ symbol: AppService.SYMBOL }) private readonly apps: AppService, @Inject({ symbol: TargetService.SYMBOL }) private readonly targets: TargetService) {}

    app() { return this.drawing; }
    state() { return (this.drawing ?? this.apps.get(this.targets.reference()))?.state ?? this.apps.everyone; }

    withApp<Result>(app: App | null, run: () => Result) {
      if (!app) return run();
      const before = this.drawing;
      this.drawing = app;
      try { return run(); } finally { this.drawing = before; }
    }
  }
  return DrawingServiceImpl;
};
