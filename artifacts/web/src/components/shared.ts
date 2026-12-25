import { createElement } from '@dooboostore/simple-web-component';
import { say, Words } from '../utils/i18n.ts';

/** a block with texts or nodes in it: texts as text, never as HTML */
export const line = (className: string, ...children: (Node | string | Words)[]) => {
  const node = createElement<HTMLDivElement>(document, 'div', { property: { className } });
  node.append(...children.map((child) => (child instanceof Words ? say(document.createElement('span'), child) : child)));
  return node;
};
