// t · tr · say: LanguageService 를 부르는 짧은 이름 (/i18n.js, 다른 저장소의 패널은 srf-viz/i18n). 주입할 수 없는 곳 (클래스 밖, 템플릿) 에서 쓴다. 글과 언어는 서비스가 든다
import type { SwcAppInterface } from '@dooboostore/simple-web-component';
import type { LanguageService } from '../services/LanguageService.ts';

export type Lang = string;  // 파일 이름: en, ko
/** 글이 하나도 없을 때의 글: 표에 둘 수 없는 단 하나 */
export const NO_TEXTS = '화면의 글이 없다: 뷰어를 다시 빌드하고 다시 켜라 · No texts: rebuild and restart the viewer';

/** 모든 언어의 글 하나. 템플릿에서는 언어마다 <span lang> 하나인 HTML 이 되고, globalStyle 이 그 가운데 하나를 보인다. 안에 든 이름은 글로 남는다 */
export class Words {
  readonly in: Record<Lang, string>;
  constructor(words: Record<Lang, string>) { this.in = words; }
  toString() { return Object.entries(this.in).map(([lang, text]) => `<span lang="${lang}">${text.replace(/[&<>]/g, (sign) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;' })[sign]!)}</span>`).join(''); }
}
export type Said = string | Words;
/** 키의 글, 또는 남이 준 글을 한 언어로 */
export type Tr = (what: Said, ...values: unknown[]) => string;
export type Shown = 'textContent' | 'title' | 'placeholder' | 'ariaLabel' | 'label';

let found: LanguageService | undefined;  // 캔버스가 그릴 때마다 부른다: 찾는 것은 한 번만
const service = () => found ??= document.querySelector<HTMLElement & SwcAppInterface>('#app')!.simpleApplication!.sim<LanguageService>(Symbol.for('LanguageService'))!;

export const t: LanguageService['t'] = (what, ...values) => service().t(what, ...values);
export const tr: Tr = (what, ...values) => service().tr(what, ...values);
export const say: LanguageService['say'] = (node, text, shown) => service().say(node, text, shown);
