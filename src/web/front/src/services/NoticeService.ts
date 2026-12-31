// 화면에 잠깐 띄우는 말. 띄우는 것은 components/Toast.ts
import { Sim } from '@dooboostore/simple-boot';
import { Subject, type ConstructorType, type Observable } from '@dooboostore/core';
import type { Said } from '../utils/i18n.ts';

export namespace NoticeService {
  export const SYMBOL = Symbol.for('NoticeService');
  export interface Notice { text: Said; ms: number; ok: boolean }
}

export interface NoticeService {
  /** ok: 됐다는 말 · 알림 (초록), 아니면 안 됐다는 말 (빨강) */
  show(text: Said, ms?: number, ok?: boolean): void;
  readonly notices: Observable<NoticeService.Notice>;
}

export default (container: symbol): ConstructorType<NoticeService> => {
  @Sim({ symbol: NoticeService.SYMBOL, container })
  class NoticeServiceImpl implements NoticeService {
    readonly notices = new Subject<NoticeService.Notice>();

    show(text: Said, ms = 4000, ok = false) { this.notices.next({ text, ms, ok }); }
  }
  return NoticeServiceImpl;
};
