import { createElement } from '@dooboostore/simple-web-component';
import { languages, textIn, type Lang } from '../utils/i18n.ts';

/** a text in every language, GlobalStyle shows one of them. Values: numbers only, a name goes through tText */
export const t = (key: string, ...values: number[]) => languages.map((lang) => `<span lang="${lang}">${textIn(lang, key, ...values)}</span>`).join('');

/** the same with a name in it that comes from another program: as text, never as HTML */
export const tText = (key: string, ...values: unknown[]) => inEach((lang) => textIn(lang, key, ...values));
export const inEach = (say: (lang: Lang) => string) => languages.map((lang) => createElement(document, 'span', { property: { lang, textContent: say(lang) } }));

/** a block with texts or nodes in it: texts as text, never as HTML */
export const line = (className: string, ...children: (Node | string)[]) => {
  const node = createElement<HTMLDivElement>(document, 'div', { property: { className } });
  node.append(...children);
  return node;
};
