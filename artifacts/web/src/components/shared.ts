import { el } from '../utils/el.ts';

/** a text in both languages, GlobalStyle shows one of them */
export const t = (en: string, ko: string) => `<span lang="en">${en}</span><span lang="ko">${ko}</span>`;

/** the same with a name in it that comes from another program: as text, never as HTML */
export const tText = (en: string, ko: string) => [el('span', { lang: 'en' }, en), el('span', { lang: 'ko' }, ko)];
