/** Styles that every page needs. style.css holds the look, plugins of other repositories use it too */
export const GlobalStyle = `
  /* Languages: VizAppBody sets --show-en and --show-ko on the body, only one of a pair t(en, ko) is seen.
     [lang] only as a block: put it into a block, a flex line or a button, not into the middle of a sentence. */
  [lang="en"] { display: var(--show-en, block); }
  [lang="ko"] { display: var(--show-ko, block); }
`;
