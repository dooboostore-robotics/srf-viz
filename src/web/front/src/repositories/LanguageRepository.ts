// 화면의 글: 모든 저장소의 artifacts/lang/*.yaml 을 게이트웨이가 모아 준 것
import { Sim } from '@dooboostore/simple-boot';
import type { ConstructorType } from '@dooboostore/core';

export namespace LanguageRepository {
  export const SYMBOL = Symbol.for('LanguageRepository');
  /** 언어 (파일 이름: en, ko) → 키 → 글 */
  export type Texts = Record<string, Record<string, string>>;
}

export interface LanguageRepository {
  texts(): Promise<LanguageRepository.Texts>;
}

export default (container: symbol): ConstructorType<LanguageRepository> => {
  @Sim({ symbol: LanguageRepository.SYMBOL, container })
  class LanguageRepositoryImpl implements LanguageRepository {
    async texts() { return (await fetch('/lang.json')).json(); }
  }
  return LanguageRepositoryImpl;
};
