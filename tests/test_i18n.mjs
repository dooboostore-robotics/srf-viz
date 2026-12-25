// artifacts/web/src/utils/i18n.ts 시험 (node): 언어마다의 글, 값 넣기
import assert from 'node:assert/strict';

globalThis.fetch = async (path) => ({ json: async () => (path === '/lang.json' ? { en: { 'a.files': 'Files: %d of %s', 'a.full': '100 %' }, ko: { 'a.files': '%2$s: 파일 %1$d개, 100%%', 'a.full': '100 %' } } : assert.fail(path)) });
const { languages, languageProblem, setLanguage, textIn, tr } = await import('../artifacts/web/src/utils/i18n.ts');

assert.deepEqual([languages, languageProblem], [['en', 'ko'], '']);
assert.equal(tr('a.files', 3, 'b'), 'Files: 3 of b');
assert.equal(tr('a.full'), '100 %');
assert.equal(tr('a.none'), 'a.none');
assert.equal(textIn('ko', 'a.files', 3, '$&'), '$&: 파일 3개, 100%');
setLanguage('ko');
assert.equal(tr('a.files', 3, 'b'), 'b: 파일 3개, 100%');

globalThis.fetch = async () => new Response('not found', { status: 404 });  // 글이 없는 옛 프로그램: 말한다
const old = await import('../artifacts/web/src/utils/i18n.ts?old');
assert.match(old.languageProblem, /다시 빌드.*rebuild/);
assert.equal(old.tr('a.files'), 'a.files');
console.log('ok');
