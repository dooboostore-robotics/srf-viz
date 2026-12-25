// artifacts/web/src/i18n.ts 시험 (node): 언어 고르기, 값 넣기, 언어 고르는 칸
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';

// 브라우저 대신: 주소 · 다시 열기
let reloads = 0;
globalThis.location = { search: '?view=3d', pathname: '/', reload: () => { ++reloads; } };
globalThis.history = { replaceState: (_, __, address) => { location.search = address.slice(1); } };
Object.defineProperty(globalThis, 'navigator', { value: { language: 'en-US' } });
globalThis.fetch = async (path) => ({ json: async () => JSON.parse(readFileSync(new URL('..' + path, import.meta.url))) });
const { fill, languageSelect, pickLanguage, tr } = await import('../artifacts/web/src/i18n.ts');
const { urlState } = await import('../artifacts/web/src/url_state.ts');

assert.deepEqual(['ko', 'en', '', 'fr', 'toString'].map((chosen) => pickLanguage(chosen, 'ko-KR')), ['ko', 'en', 'ko', 'ko', 'ko']);
assert.equal(pickLanguage('', 'fr-FR'), 'en');
assert.equal(tr('Files: %d of %s', 3, 'a'), 'Files: 3 of a');
assert.equal(tr('100 %'), '100 %');
assert.equal(fill('%2$s: %1$s 100%%', ['a', '$&']), '$&: a 100%');

// 고르는 칸 대신: 넣은 것 · 고른 것 · 바꾸기
globalThis.Option = class { constructor(text, value, _, selected) { Object.assign(this, { text, value, selected }); } };
const select = (make) => {
  const one = { options: [], append(option) { this.options.push(option); }, addEventListener(_, act) { this.choose = (value) => { this.value = value; act(); }; } };
  make(one);
  return one;
};
const chosen = (one) => one.options.map((option) => option.text + ' ' + option.selected);
urlState.get('view');
urlState.start();
const english = select(languageSelect);
assert.deepEqual(chosen(english), ['EN true', 'KO false']);
assert.equal(tr('Displays'), 'Displays');
english.choose('ko');
assert.deepEqual([location.search, reloads], ['?view=3d&lang=ko', 1]);

const korean = await import('../artifacts/web/src/i18n.ts?reloaded');  // 다시 연 화면
assert.equal(korean.tr('Displays'), JSON.parse(readFileSync(new URL('../lang/ko.json', import.meta.url))).Displays);
assert.notEqual(korean.tr('Displays'), 'Displays');
assert.equal(korean.languageProblem, '');
const again = select(korean.languageSelect);
assert.deepEqual(chosen(again), ['EN false', 'KO true']);

globalThis.fetch = async () => new Response('not found', { status: 404 });  // 번역표가 없는 옛 프로그램: 말한다
assert.match((await import('../artifacts/web/src/i18n.ts?old')).languageProblem, /다시 빌드.*rebuild/);
again.choose('en');  // 브라우저의 언어면 주소에서 뺀다
assert.deepEqual([location.search, reloads], ['?view=3d', 2]);
console.log('ok');
process.exit(0);  // url_state 의 미룬 쓰기를 기다리지 않는다
