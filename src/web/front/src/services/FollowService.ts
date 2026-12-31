// 따라가기: 2D · 3D 가 기준 ★ 을 화면 가운데에 두나. 손으로 끌면 꺼진다. 주소의 follow=0
import { Inject, Sim } from '@dooboostore/simple-boot';
import { Subject, type ConstructorType, type Observable } from '@dooboostore/core';
import { AddressRepository } from '../repositories/AddressRepository.ts';

export namespace FollowService {
  export const SYMBOL = Symbol.for('FollowService');
}

export interface FollowService {
  on(): boolean;
  /** 그대로면 아무 일도 없다: 끄는 동안 움직일 때마다 불러도 된다 */
  set(on: boolean): void;
  readonly changes: Observable<boolean>;
}

export default (container: symbol): ConstructorType<FollowService> => {
  @Sim({ symbol: FollowService.SYMBOL, container })
  class FollowServiceImpl implements FollowService {
    private following: boolean;
    readonly changes = new Subject<boolean>();

    constructor(@Inject({ symbol: AddressRepository.SYMBOL }) private readonly address: AddressRepository) { this.following = address.values('follow')[0] !== '0'; }

    on() { return this.following; }
    set(on: boolean) {
      if (on === this.following) return;
      this.following = on;
      this.address.keep({ follow: on ? [] : ['0'] });
      this.changes.next(on);
    }
  }
  return FollowServiceImpl;
};
