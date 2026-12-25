import { createElement } from '@dooboostore/simple-web-component';

/** a text in both languages, GlobalStyle shows one of them */
export const t = (en: string, ko: string) => `<span lang="en">${en}</span><span lang="ko">${ko}</span>`;

/** the same with a name in it that comes from another program: as text, never as HTML */
export const tText = (en: string, ko: string) => [['en', en], ['ko', ko]].map(([lang, textContent]) => createElement(document, 'span', { property: { lang, textContent } }));

/** a block with texts or nodes in it: texts as text, never as HTML */
export const line = (className: string, ...children: (Node | string)[]) => {
  const node = createElement<HTMLDivElement>(document, 'div', { property: { className } });
  node.append(...children);
  return node;
};
