// artifacts/web/src/utils/i18n.ts 시험 (node): 언어마다의 글, 값 넣기
import assert from 'node:assert/strict';

globalThis.fetch = async (path) => ({ json: async () => (path === '/lang.json' ? { en: { 'a.files': 'Files: %d of %s', 'a.full': '100 %' }, ko: { 'a.files': '%2$s: 파일 %1$d개, 100%%', 'a.full': '100 %' } } : assert.fail(path)) });
const { languages, languageProblem, setLanguage, t, textIn, tr } = await import('../artifacts/web/src/utils/i18n.ts');

assert.deepEqual([languages, languageProblem], [['en', 'ko'], '']);
assert.equal(tr('a.files', 3, 'b'), 'Files: 3 of b');
assert.equal(tr('a.full'), '100 %');
assert.equal(tr('a.none'), 'a.none');
assert.equal(textIn('ko', 'a.files', 3, '$&'), '$&: 파일 3개, 100%');
setLanguage('ko');
assert.equal(tr('a.files', 3, 'b'), 'b: 파일 3개, 100%');
// 여러 언어를 한 번에: 템플릿에서는 HTML 이 되고, 안에 든 이름은 글로 남는다. 글 안의 글도 언어마다
const files = t('a.files', 3, '<b>');
assert.deepEqual(files.in, { en: 'Files: 3 of <b>', ko: '<b>: 파일 3개, 100%' });
assert.equal(`${files}`, '<span lang="en">Files: 3 of &lt;b&gt;</span><span lang="ko">&lt;b&gt;: 파일 3개, 100%</span>');
assert.deepEqual(t((tr) => `pak: ${tr(files)}`).in.en, 'pak: Files: 3 of <b>');
assert.equal(tr(files), files.in.ko);

globalThis.fetch = async () => new Response('not found', { status: 404 });  // 글이 없는 옛 프로그램: 말한다
const old = await import('../artifacts/web/src/utils/i18n.ts?old');
assert.match(old.languageProblem, /다시 빌드.*rebuild/);
assert.equal(old.tr('a.files'), 'a.files');
console.log('ok');
