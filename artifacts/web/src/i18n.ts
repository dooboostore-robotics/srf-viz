// 화면의 글: 소스는 영어, 한국어는 게이트웨이가 주는 표 (저장소마다의 lang/ko.json 을 모은 것)
//   ?lang=ko|en 이 먼저, 없으면 브라우저의 언어 (한국어면 한국어, 나머지는 영어)
import { urlState } from './url_state.ts';

const NAMES = { en: 'English', ko: '한국어' };
export type Language = keyof typeof NAMES;
const known = (code: string): code is Language => Object.hasOwn(NAMES, code);
export const pickLanguage = (chosen: string, browser: string): Language => (known(chosen) ? chosen : browser.toLowerCase().startsWith('ko') ? 'ko' : 'en');
const browser = pickLanguage('', globalThis.location ? navigator.language ?? '' : '');  // node 의 시험은 늘 영어
export const language = globalThis.location ? pickLanguage(urlState.get('lang') ?? '', browser) : 'en';

let table: Record<string, string> = {};
if (language === 'ko') {
  try { table = await (await fetch('/lang/ko.json')).json(); } catch (error) { console.warn('no Korean table, showing English', error); }
}
// 화면 파일은 폴더에서 바로 읽고 번역표는 프로그램 안에 있다: 옛 프로그램이면 표가 없다. 표가 없으니 두 언어로 적는다
export const languageProblem = language === 'ko' && Object.keys(table).length === 0
  ? '한국어 번역표가 없다: 뷰어를 다시 빌드하고 다시 켜라 · No Korean texts: rebuild and restart the viewer' : '';

// 번역의 %s 에 값을 차례로 넣는다. %2$s = 둘째 값
export function fill(text: string, values: readonly unknown[]): string {
  let next = 0;
  return text.replace(/%(?:(\d+)\$)?([sd%])/g, (_all, index: string | undefined, kind: string) => (kind === '%' ? '%' : String(values[index ? Number(index) - 1 : next++])));
}
export const tr = (text: string, ...values: unknown[]): string => (values.length ? fill(table[text] ?? text, values) : table[text] ?? text);

// HTML 에 적힌 글: data-t 가 붙은 것의 첫 글 · title · aria-label
export function translatePage() {
  document.documentElement.lang = language;
  for (const node of document.querySelectorAll('[data-t]')) {
    for (const name of ['title', 'aria-label']) {
      const text = node.getAttribute(name);
      if (text !== null) node.setAttribute(name, tr(text));
    }
    const text = node.firstChild;
    if (text instanceof Text && text.data.trim()) text.data = text.data.replace(text.data.trim(), () => tr(text.data.trim()));
  }
}

// 머리줄의 언어 고르기: 고르면 주소의 lang 에 남고 (브라우저의 언어면 뺀다) 다시 연다
export function languageSelect(select: HTMLSelectElement) {
  for (const code of Object.keys(NAMES)) select.append(new Option(code.toUpperCase(), code, false, code === language));
  select.title = NAMES[language];
  select.addEventListener('change', () => {
    urlState.set('lang', select.value === browser ? null : select.value);
    urlState.flush();
    location.reload();
  });
}
