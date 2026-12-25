// artifacts/web/src/utils/{i18n,lang}.ts 시험 (node): 언어 고르기, 값 넣기, 고른 언어를 주소에 남기기
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';

globalThis.window = globalThis;
globalThis.location = { search: '?view=3d', pathname: '/' };
// 라우터 대신: 주소
const router = { getSearchParams: () => new URLSearchParams(location.search), getPathName: () => '/', replace: (address) => { location.search = address.slice(1); } };
Object.defineProperty(globalThis, 'navigator', { value: { language: 'en-US' } });
globalThis.fetch = async (path) => ({ json: async () => JSON.parse(readFileSync(new URL('..' + path, import.meta.url))) });
const { persistLang, pickLang, resolveInitialLang } = await import('../artifacts/web/src/utils/lang.ts');
const { urlState } = await import('../artifacts/web/src/utils/url_state.ts');
urlState.connect(router);
const { tr } = await import('../artifacts/web/src/utils/i18n.ts');

assert.deepEqual(['ko', 'en', '', 'fr', 'toString'].map((chosen) => pickLang(chosen, 'ko-KR')), ['ko', 'en', 'ko', 'ko', 'ko']);
assert.equal(pickLang('', 'fr-FR'), 'en');
assert.equal(tr('Files: %d of %s', 3, 'a'), 'Files: 3 of a');
assert.equal(tr('100 %'), '100 %');
assert.equal(tr('%2$s: %1$s 100%%', 'a', '$&'), '$&: a 100%');

// 고른 언어는 주소에 남고, 브라우저의 언어면 뺀다
urlState.get('view');
urlState.start();
assert.equal(tr('Displays'), 'Displays');
persistLang(globalThis, 'ko');
assert.equal(location.search, '?view=3d&lang=ko');
assert.equal(resolveInitialLang(globalThis), 'ko');

const korean = await import('../artifacts/web/src/utils/i18n.ts?reloaded');  // 다시 연 화면
assert.equal(korean.tr('Displays'), JSON.parse(readFileSync(new URL('../lang/ko.json', import.meta.url))).Displays);
assert.notEqual(korean.tr('Displays'), 'Displays');
assert.equal(korean.languageProblem, '');

globalThis.fetch = async () => new Response('not found', { status: 404 });  // 번역표가 없는 옛 프로그램: 말한다
assert.match((await import('../artifacts/web/src/utils/i18n.ts?old')).languageProblem, /다시 빌드.*rebuild/);
persistLang(globalThis, 'en');
assert.equal(location.search, '?view=3d');
console.log('ok');
process.exit(0);  // url_state 의 미룬 쓰기를 기다리지 않는다
