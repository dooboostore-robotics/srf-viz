// src/web/front/src/plugin-parts/fill_choice.ts 시험 (node): C++ core/fill_choice.hpp 와 같은 답 (tests/core/test_fill_choice.cpp)
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';

const texts = readFileSync(new URL('../artifacts/lang/default.yaml', import.meta.url), 'utf8').matchAll(/^  (".*?"): (".*")$/gm);
const english = new Map([...texts].map((row) => [JSON.parse(row[1]), JSON.parse(row[2])]));
const tr = (what, ...values) => what.in?.en ?? (english.get(what) ?? what).replace(/%s/g, () => { const value = values.shift(); return value.in?.en ?? value; });
globalThis.document = { querySelector: () => ({ simpleApplication: { sim: () => ({ t: (what, ...values) => ({ in: { en: typeof what === 'function' ? what(tr) : tr(what, ...values) } }) }) } }) };  // the LanguageService of the page
const { FillChoice, diameterOf } = await import('../src/web/front/src/plugin-parts/fill_choice.ts');

const labels = (fill) => fill.choices().map(([, label]) => label.in.en);
const fill = new FillChoice();
assert.equal(fill.read('none', '0.3'), '');  // 고른 것이 없으면 노드의 값
assert.equal(fill.shown(), 'none');
assert.deepEqual(labels(fill), ['None', 'Small holes only 0.3 m (from the settings file)', 'All of it']);
assert.equal(fill.diameter(), '0.3');

fill.picked = 'none';
fill.read('');
assert.equal(fill.read('full'), 'none');  // 노드가 다시 떴다: 고른 값을 한 번 보낸다
assert.equal(fill.shown(), 'none');
assert.equal(fill.read('none'), '');
assert.equal(fill.read('0.3'), '');  // 다른 곳에서 바꿨다 (또는 거절됐다)
assert.equal(fill.shown(), '0.3');
fill.read('');
assert.equal(fill.read('full'), '');  // 옛 고름은 다시 보내지 않는다

const loaded = new FillChoice();  // 불러온 지도의 칸
loaded.full = false;
loaded.value = '0.3';
assert.deepEqual([labels(loaded), loaded.diameter()], [['None', 'Diameter'], '0.3']);

assert.equal(diameterOf(' 0.30 ').value, '0.3');
for (const wrong of ['', 'abc', '0', '-1', '11', '1e999', '0.1m']) assert.ok(diameterOf(wrong).error, wrong);
