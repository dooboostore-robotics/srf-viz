// 화면의 글과 지금 언어. 코드는 키만 든다. 언어를 고르는 것은 VizAppBody
import { Inject, Sim } from '@dooboostore/simple-boot';
import type { ConstructorType } from '@dooboostore/core';
import { LanguageRepository } from '../repositories/LanguageRepository.ts';
import { Words, type Lang, type Said, type Shown, type Tr } from '../utils/i18n.ts';

export namespace LanguageService {
  export const SYMBOL = Symbol.for('LanguageService');
}

export interface LanguageService {
  /** 글을 읽어 온다. 화면의 부품을 만들기 전에 한 번 */
  load(): Promise<void>;
  /** 글이 없으면 왜 없는지, 있으면 '' */
  problem(): string;
  languages(): Lang[];
  choose(language: Lang): void;
  /** 화면에 적을 글, 모든 언어로: t('키', 값들), 이어 붙이려면 t((tr) => `${name}: ${tr('키')}`) */
  t(what: Said | ((tr: Tr) => string), ...values: unknown[]): Words;
  /** 지금 언어의 글: canvas 와 브라우저의 창 (confirm) 에만 */
  tr: Tr;
  /** 요소에 글을 적는다. <span> 을 담지 못하는 것 (option, title) 은 모든 언어를 data-said 에 들고 있다가 sayAgain() 이 바꾼다 */
  say<T extends HTMLElement>(node: T, text: Said, shown?: Shown): T;
  /** 언어가 바뀐 뒤 */
  sayAgain(page: ParentNode): void;
}

export default (container: symbol): ConstructorType<LanguageService> => {
  @Sim({ symbol: LanguageService.SYMBOL, container })
  class LanguageServiceImpl implements LanguageService {
    private texts: LanguageRepository.Texts = { en: {} };
    private language: Lang = 'en';
    private missing = '';

    constructor(@Inject({ symbol: LanguageRepository.SYMBOL }) private readonly repository: LanguageRepository) {}

    async load() {
      try {
        this.texts = await this.repository.texts();
      } catch (error) {  // 페이지는 폴더에서 읽고 글은 프로그램 안에 있다: 옛 프로그램에는 없다
        console.warn('no texts', error);
        this.missing = '화면의 글이 없다: 뷰어를 다시 빌드하고 다시 켜라 · No texts: rebuild and restart the viewer';
      }
    }
    problem() { return this.missing; }
    languages() { return Object.keys(this.texts); }
    choose(language: Lang) { this.language = language; }

    t(what: Said | ((tr: Tr) => string), ...values: unknown[]) {
      return new Words(Object.fromEntries(this.languages().map((lang) => [lang, typeof what === 'function' ? what(this.speaker(lang)) : this.speaker(lang)(what, ...values)])));
    }
    tr(what: Said, ...values: unknown[]) { return this.speaker(this.language)(what, ...values); }

    say<T extends HTMLElement>(node: T, text: Said, shown: Shown = 'textContent'): T {
      const target = node as HTMLElement & { placeholder?: string; label?: string }, words = text instanceof Words ? text : null, languages = this.languages();
      if (shown === 'textContent' && node.tagName !== 'OPTION') {
        if (!words) { if (node.textContent !== text || node.childElementCount) node.textContent = text as string; }
        else if (node.childNodes.length === languages.length && languages.every((lang, i) => node.children[i]?.tagName === 'SPAN' && (node.children[i] as HTMLElement).lang === lang)) {
          // 같은 span 에 새 글만: 누르고 있는 동안 바뀌는 값의 span 을 갈면 click 이 되지 않는다
          languages.forEach((lang, i) => { const span = node.children[i]; if (span.textContent !== words.in[lang]) span.textContent = words.in[lang]; });
        } else node.innerHTML = String(words);
        return node;
      }
      const now = words ? this.tr(words) : text as string;
      if (target[shown] !== now) target[shown] = now;
      const kept = { ...JSON.parse(node.dataset.said ?? '{}'), [shown]: words?.in }, said = JSON.stringify(kept);
      if (said === '{}') delete node.dataset.said;
      else if (node.dataset.said !== said) node.dataset.said = said;
      return node;
    }

    sayAgain(page: ParentNode) {
      for (const node of page.querySelectorAll<HTMLElement>('[data-said]')) {
        for (const [shown, words] of Object.entries(JSON.parse(node.dataset.said!))) Object.assign(node, { [shown]: (words as Record<Lang, string>)[this.language] });
      }
    }

    private speaker(lang: Lang): Tr {
      return (what, ...values) => (what instanceof Words ? what.in[lang] : this.textIn(lang, what, values.map((value) => (value instanceof Words ? value.in[lang] : value))));
    }

    /** 한 언어의 글에 값을 차례로 넣는다. %2$s = 둘째 값 */
    private textIn(lang: Lang, key: string, values: unknown[]): string {
      const own = this.texts[lang]?.[key] ?? key;
      if (!values.length) return own;
      let next = 0;
      return own.replace(/%(?:(\d+)\$)?([sd%])/g, (_all, index: string | undefined, kind: string) => (kind === '%' ? '%' : String(values[index ? Number(index) - 1 : next++])));
    }
  }
  return LanguageServiceImpl;
};
