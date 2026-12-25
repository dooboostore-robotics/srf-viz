// The texts of the page: artifacts/lang/*.yaml of every repository, brought together by the gateway. The code holds keys. VizAppBody chooses the language
let tables: Record<string, Record<string, string>> = { en: {} };  // language → key → text
let problem = '';
try {
  tables = await (await fetch('/lang.json')).json();
} catch (error) {  // the page is read from a folder, the texts are inside the program: an old program has none
  console.warn('no texts', error);
  problem = '화면의 글이 없다: 뷰어를 다시 빌드하고 다시 켜라 · No texts: rebuild and restart the viewer';
}
export const languageProblem = problem;

export type Lang = string;  // the name of the file: en, ko
export const languages: Lang[] = Object.keys(tables);
export let language: Lang = 'en';
export const setLanguage = (to: Lang) => { language = to; };

/** the text in one language, with the values put in one after the other. %2$s = the second value */
export function textIn(lang: Lang, key: string, ...values: unknown[]): string {
  const own = tables[lang]?.[key] ?? key;
  if (!values.length) return own;
  let next = 0;
  return own.replace(/%(?:(\d+)\$)?([sd%])/g, (_all, index: string | undefined, kind: string) => (kind === '%' ? '%' : String(values[index ? Number(index) - 1 : next++])));
}
/** the text in the language of the page */
export const tr = (key: string, ...values: unknown[]) => textIn(language, key, ...values);
