// 화면의 글: 소스는 영어, 한국어는 게이트웨이가 주는 표 (저장소마다의 lang/ko.json 을 모은 것). 언어 고르기는 lang.ts
import { type Lang, resolveInitialLang } from './lang.ts';

export const language: Lang = globalThis.location ? resolveInitialLang(window) : 'en';  // node 의 시험은 영어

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
