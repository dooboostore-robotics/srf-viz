// 주소 (query): 화면에서 고른 것이 남는 곳. 기본과 다른 것만, 여럿이면 이름을 되풀이한다 (targets=pak&targets=pa23)
import { Inject, Sim } from '@dooboostore/simple-boot';
import type { ConstructorType } from '@dooboostore/core';
import { Router, StorageUtils } from '@dooboostore/core-web';

const LAST = 'srf.view';
const SECRET = /token|pin$|pass|secret|password/i;

export namespace AddressRepository {
  export const SYMBOL = Symbol.for('AddressRepository');
  export interface Switch { key: string; on: boolean; standard: boolean }
}

export interface AddressRepository {
  /** 한 번, 화면이 주소를 읽기 전에. 주소만 치면 이 브라우저가 마지막에 본 것을 연다. 비밀은 주소에 남기지 않는다 */
  open(): void;
  /** 값은 남이 준 글이다: 아는 값인지 보고, HTML 로 넣지 않는다 */
  values(name: string): string[];
  /** 쉼표로 이은 수들. 하나라도 수가 아니면 [] */
  numbers(name: string): number[];
  /** 켜고 끄는 것 여럿이 한 이름에: 기본과 다른 것만 'a' · '-b' (a 를 켰다, b 를 껐다) */
  isOn(name: string, key: string, standard: boolean): boolean;
  /** 이렇게 켜고 끄면 그 이름에 남길 값들 */
  switched(name: string, switches: AddressRepository.Switch[]): string[];
  /** { 이름: 값들 }, [] = 기본값 (주소에서 뺀다) */
  keep(params: Record<string, string[]>): void;
}

export default (container: symbol): ConstructorType<AddressRepository> => {
  @Sim({ symbol: AddressRepository.SYMBOL, container })
  class AddressRepositoryImpl implements AddressRepository {
    constructor(@Inject({ type: Router }) private readonly router: Router) {}

    open() {
      const router = this.router, secrets = [...router.getSearchParams().keys()].filter((name) => SECRET.test(name));
      if (secrets.length) router.replaceDeleteSearchParam(secrets);
      try {
        const last = router.getSearch() ? '' : StorageUtils.getLocalStorageItem(LAST, window);
        if (last) router.replace(`${router.getPathName()}?${last}`);
      } catch { /* 아무것도 간직하지 않는 브라우저: 기본값 */ }
      router.observable.subscribe(({ triggerPoint, searchParams }) => {
        if (triggerPoint !== 'end') return;
        const shown = new URLSearchParams(searchParams);
        shown.delete('debug');
        try { StorageUtils.setLocalStorageItem(LAST, shown.toString(), window); } catch { /* 주소에만 남는다 */ }
      });
    }

    values(name: string) { return this.router.getSearchParams().getAll(name).filter(Boolean); }

    numbers(name: string) {
      const all = this.values(name)[0]?.split(',').map((item) => (item.trim() ? Number(item) : NaN)) ?? [];
      return all.every(Number.isFinite) ? all : [];
    }

    isOn(name: string, key: string, standard: boolean) {
      const values = this.values(name);
      return values.includes(key) || (!values.includes('-' + key) && standard);
    }
    switched(name: string, switches: AddressRepository.Switch[]) {
      const known = new Set(switches.flatMap(({ key }) => [key, '-' + key]));
      return [...this.values(name).filter((item) => !known.has(item)), ...switches.filter(({ on, standard }) => on !== standard).map(({ key, on }) => (on ? key : '-' + key))];
    }

    keep(params: Record<string, string[]>) {  // 그대로면 쓰지 않는다: 브라우저는 주소를 너무 자주 바꾸는 것을 막는다
      if (Object.entries(params).some(([name, values]) => values.join('\n') !== this.values(name).join('\n'))) this.router.replaceUpsertSearchParam(params);
    }
  }
  return AddressRepositoryImpl;
};
