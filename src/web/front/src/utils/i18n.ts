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
/** A text in every language. In a template it is HTML, one <span lang> for each, and GlobalStyle shows one of them. Names in it stay text */
export class Words {
  readonly in: Record<Lang, string>;
  constructor(words: Record<Lang, string>) { this.in = words; }
  toString() { return languages.map((lang) => `<span lang="${lang}">${this.in[lang].replace(/[&<>]/g, (sign) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;' })[sign]!)}</span>`).join(''); }
}
export type Said = string | Words;
/** the text of a key, or what somebody else says, in one language */
export type Tr = (what: Said, ...values: unknown[]) => string;
const speaker = (lang: Lang): Tr => (what, ...values) => (what instanceof Words ? what.in[lang] : textIn(lang, what, ...values.map((value) => (value instanceof Words ? value.in[lang] : value))));

/** a text for the page: t('key', values) or, put together, t((tr) => `${name}: ${tr('key')}`) */
export const t = (what: Said | ((tr: Tr) => string), ...values: unknown[]) =>
  new Words(Object.fromEntries(languages.map((lang) => [lang, typeof what === 'function' ? what(speaker(lang)) : speaker(lang)(what, ...values)])));
/** the text in the language of the page now: only for a canvas and for windows of the browser (confirm) */
export const tr: Tr = (what, ...values) => speaker(language)(what, ...values);

type Shown = 'textContent' | 'title' | 'placeholder' | 'ariaLabel' | 'label';
/** Writes a text on an element. What cannot hold a <span> (an option, a title) keeps every language in data-said, sayAgain() takes the other one */
export function say<T extends HTMLElement>(node: T, text: Said, shown: Shown = 'textContent'): T {
  const target = node as HTMLElement & { placeholder?: string; label?: string }, words = text instanceof Words ? text : null;
  if (shown === 'textContent' && node.tagName !== 'OPTION') {
    if (!words) { if (node.textContent !== text || node.childElementCount) node.textContent = text as string; }
    else if (node.childNodes.length === languages.length && languages.every((lang, i) => node.children[i]?.tagName === 'SPAN' && (node.children[i] as HTMLElement).lang === lang)) {
      // the same spans with new texts: a press on a value that changes until the release would be no click if its span were replaced
      languages.forEach((lang, i) => { const span = node.children[i]; if (span.textContent !== words.in[lang]) span.textContent = words.in[lang]; });
    } else node.innerHTML = String(words);
    return node;
  }
  const now = words ? tr(words) : text as string;
  if (target[shown] !== now) target[shown] = now;
  const kept = { ...JSON.parse(node.dataset.said ?? '{}'), [shown]: words?.in }, said = JSON.stringify(kept);
  if (said === '{}') delete node.dataset.said;
  else if (node.dataset.said !== said) node.dataset.said = said;
  return node;
}
/** after the language changed */
export function sayAgain(page: ParentNode) {
  for (const node of page.querySelectorAll<HTMLElement>('[data-said]')) {
    for (const [shown, words] of Object.entries(JSON.parse(node.dataset.said!))) Object.assign(node, { [shown]: (words as Record<Lang, string>)[language] });
  }
}
