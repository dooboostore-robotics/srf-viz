// 화면의 글: 소스는 영어, 한국어는 게이트웨이가 주는 표 (저장소마다의 lang/ko.json 을 모은 것). 언어 고르기는 VizAppBody
import type { Lang } from '../VizAppBody.ts';

export const language: Lang = globalThis.document?.documentElement?.lang === 'ko' ? 'ko' : 'en';  // node 의 시험은 영어

let table: Record<string, string> = {};
if (language === 'ko') {
  try { table = await (await fetch('/lang/ko.json')).json(); } catch (error) { console.warn('no Korean table, showing English', error); }
}
// 화면 파일은 폴더에서 바로 읽고 번역표는 프로그램 안에 있다: 옛 프로그램이면 표가 없다. 표가 없으니 두 언어로 적는다
export const languageProblem = language === 'ko' && Object.keys(table).length === 0
  ? '한국어 번역표가 없다: 뷰어를 다시 빌드하고 다시 켜라 · No Korean texts: rebuild and restart the viewer' : '';

// 옮긴 글. %s 에 값을 차례로 넣는다. %2$s = 둘째 값
export function tr(text: string, ...values: unknown[]): string {
  const own = table[text] ?? text;
  if (!values.length) return own;
  let next = 0;
  return own.replace(/%(?:(\d+)\$)?([sd%])/g, (_all, index: string | undefined, kind: string) => (kind === '%' ? '%' : String(values[index ? Number(index) - 1 : next++])));
}
