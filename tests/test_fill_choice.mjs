// www/plugins/fill_choice.js 시험 (node): C++ core/fill_choice.hpp 와 같은 답 (tests/core/test_fill_choice.cpp)
import assert from 'node:assert/strict';
import { FillChoice, diameterOf } from '../www/plugins/fill_choice.js';

const keys = (fill) => fill.choices().map(([key]) => key), labels = (fill) => fill.choices().map(([, label]) => label);
const fill = new FillChoice();
assert.equal(fill.shown(), 'full');  // 노드가 없다: 저장된 그대로
assert.deepEqual(keys(fill), ['none', 'full']);
assert.equal(fill.read('none', '0.3'), '');  // 고른 것이 없으면 노드의 값
assert.equal(fill.shown(), 'none');
assert.deepEqual(labels(fill), ['없음', '작은 구멍만 (설정 파일 값 0.3 m)', '전부']);
assert.equal(fill.diameter(), '0.3');

fill.read('');
fill.picked = 'none';
assert.equal(fill.shown(), 'none');
assert.equal(fill.read('full'), 'none');  // 노드가 생겼다: 고른 값을 한 번 보낸다
assert.equal(fill.shown(), 'none');
assert.equal(fill.read('none'), '');
assert.equal(fill.read('0.3'), '');  // 다른 곳에서 바꿨다 (또는 거절됐다)
assert.equal(fill.shown(), '0.3');
fill.read('');
assert.equal(fill.read('full'), '');  // 옛 고름은 다시 보내지 않는다

fill.picked = '0.15';
fill.read('0.15');
fill.read('');
assert.equal(fill.shown(), 'none');  // 불러온 면에 지름이 없으면 고를 수 없다
fill.sizes = true;
assert.deepEqual([fill.shown(), fill.limit()], ['0.15', 0.15]);
assert.equal(fill.read('none'), '0.15');

// 불러온 지도의 본래 값
const old = new FillChoice();
old.saved = { filled: true, value: '' };  // 옛 지도: 채운 면이 있다는 것만 안다
assert.deepEqual(labels(old), ['없음', '전부 (저장된 그대로)']);
assert.equal(old.facesText(2778260, 3908100), '채운 면 278만 / 391만');
assert.equal(old.savedText(), '불러온 지도는 채워서 저장됐다 (채운 값은 지도에 적혀 있지 않다)');
old.saved = { filled: true, value: 'full' };
assert.deepEqual(labels(old), ['없음', '전부 (저장된 값)']);
old.saved = { filled: false, value: '' };
old.picked = 'full';
assert.deepEqual([labels(old), old.shown(), old.limit()], [['채운 면 없이 저장됨'], 'none', 0]);
const part = new FillChoice();
part.saved = { filled: true, value: '0.3' };
part.sizes = true;
assert.deepEqual([labels(part), part.shown(), part.limit()], [['없음', '작은 구멍만 (저장된 값 0.3 m)'], '0.3', Infinity]);
part.picked = '0.1';
assert.equal(part.limit(), 0.1);
part.read('none', 'none');
assert.equal(part.savedText(), '불러온 지도는 0.3 m 까지 채워서 저장됐다');
assert.equal(part.facesText(900, 1000), '불러온 지도 채운 면 900 / 1000');

assert.equal(diameterOf(' 0.30 ').value, '0.3');
for (const wrong of ['', 'abc', '0', '-1', '11', '1e999', '0.1m']) assert.ok(diameterOf(wrong).error, wrong);

// 주소에서 되살린 값은 보기만: 노드가 생겨도 보내지 않고 노드의 값을 보인다
const linked = new FillChoice();
linked.opened = 'none';
assert.deepEqual([linked.shown(), linked.limit()], ['none', 0]);
assert.equal(linked.read('full'), '');
assert.equal(linked.shown(), 'full');
linked.read('');
assert.equal(linked.shown(), 'none');
