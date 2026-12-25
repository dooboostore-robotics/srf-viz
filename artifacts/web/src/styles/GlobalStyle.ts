import { languages } from '../utils/i18n.ts';

/** Styles that every page needs. style.css holds the look, plugins of other repositories use it too */
export const GlobalStyle = `
  /* Languages: VizAppBody sets --show-<language> on the body, of the texts of t(key) only one is seen.
     [lang] only as a block: put it into a block, a flex line or a button, not into the middle of a sentence. */
  ${languages.map((lang) => `[lang="${lang}"] { display: var(--show-${lang}, block); }`).join('\n  ')}
`;
