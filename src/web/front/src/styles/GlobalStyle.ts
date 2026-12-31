import type { Lang } from '../utils/i18n.ts';

/** Styles that every page needs. style.css holds the look, plugins of other repositories use it too */
export const globalStyle = (languages: Lang[]) => `
  /* Languages: VizAppBody sets --show-<language> on the body, of the texts of t(key) only one is seen */
  ${languages.map((lang) => `span[lang="${lang}"] { display: var(--show-${lang}, inline); }`).join('\n  ')}
`;
