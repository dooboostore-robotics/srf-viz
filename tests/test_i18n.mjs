// artifacts/web/src/utils/i18n.ts 시험 (node): 값 넣기, 번역표
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';

const page = globalThis.document = { documentElement: { lang: 'en' } };  // VizAppBody 가 적는다
globalThis.fetch = async (path) => ({ json: async () => JSON.parse(readFileSync(new URL('..' + path, import.meta.url))) });
const { tr } = await import('../artifacts/web/src/utils/i18n.ts');

assert.equal(tr('Files: %d of %s', 3, 'a'), 'Files: 3 of a');
assert.equal(tr('100 %'), '100 %');
assert.equal(tr('%2$s: %1$s 100%%', 'a', '$&'), '$&: a 100%');

assert.equal(tr('Displays'), 'Displays');

page.documentElement.lang = 'ko';
const korean = await import('../artifacts/web/src/utils/i18n.ts?reloaded');  // 다시 연 화면
assert.equal(korean.tr('Displays'), JSON.parse(readFileSync(new URL('../lang/ko.json', import.meta.url))).Displays);
assert.notEqual(korean.tr('Displays'), 'Displays');
assert.equal(korean.languageProblem, '');

globalThis.fetch = async () => new Response('not found', { status: 404 });  // 번역표가 없는 옛 프로그램: 말한다
assert.match((await import('../artifacts/web/src/utils/i18n.ts?old')).languageProblem, /다시 빌드.*rebuild/);
console.log('ok');
