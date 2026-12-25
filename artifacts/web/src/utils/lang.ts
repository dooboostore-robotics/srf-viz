// 다국어: 처음 언어는 주소의 lang, 없으면 브라우저의 언어 (한국어면 한국어, 나머지는 영어).
// 발행: VizAppBody / 구독: @subscribeSwcAppMessageBehaviorConnectedDone(LANG_CHANGED)
import { urlState } from './url_state.ts';

export const LANG_CHANGED = 'viz:lang-changed';

export const LANGS = { en: 'English', ko: '한국어' };
export type Lang = keyof typeof LANGS;

const isLang = (code: string): code is Lang => Object.hasOwn(LANGS, code);
export const pickLang = (chosen: string, browser: string): Lang => (isLang(chosen) ? chosen : browser.toLowerCase().startsWith('ko') ? 'ko' : 'en');

const browserLang = (w: Window) => pickLang('', w.navigator.language ?? '');
export const resolveInitialLang = (w: Window): Lang => pickLang(urlState.get('lang') ?? '', browserLang(w));

/** 고른 언어를 주소에 남긴다 (브라우저의 언어면 뺀다) */
export const persistLang = (w: Window, lang: Lang): void => {
  urlState.set('lang', lang === browserLang(w) ? null : lang);
  urlState.flush();
};
