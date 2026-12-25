// artifacts/web/src/utils/url_state.ts 시험 (node): 주소 ↔ 화면 상태
import assert from 'node:assert/strict';
import { UrlState } from '../artifacts/web/src/utils/url_state.ts';

// 라우터 대신: 받은 주소와 마지막에 쓴 주소
const open = (search, last = '') => {
  const page = { getSearchParams: () => new URLSearchParams(search), getPathName: () => '/', replace(address) { page.query = address.replace(/^\/\??/, ''); } };
  Object.defineProperty(globalThis, 'localStorage', { configurable: true, value: { getItem: () => last, setItem() {} } });
  const state = new UrlState();
  state.connect(page);
  return [state, page];
};

const [state, page] = open('?view=3d&fill.pak=0.3&token=abc&PIN=123456&junk=1');
assert.deepEqual([state.get('view'), state.get('fill.pak'), state.get('follow')], ['3d', '0.3', null]);
state.set('follow', '0');
state.flush();
assert.equal(page.query, undefined);  // 플러그인이 다 읽기 전에는 안 쓴다
state.start();
state.flush();
assert.equal(page.query, 'view=3d&fill.pak=0.3&follow=0');  // 아무도 안 물어본 것 (비밀값 · 모르는 것) 은 사라진다
for (const secret of ['token', 'pin', 'password', 'peer_token', 'secret.pak']) assert.throws(() => state.set(secret, 'x'), secret);
state.set('follow', null);  // 기본값은 안 적는다
state.set('view', '');
state.flush();
assert.equal(page.query, 'fill.pak=0.3');

// 이름 여럿 · 켬 끔
state.setList('topicsoff', ['a/b', 'x,y', '50%']);
assert.deepEqual(state.list('topicsoff'), ['a/b', 'x,y', '50%']);
state.setFlag('displays', 'scan', false, true);
state.setFlag('displays', 'map', true, false);
state.setFlag('displays', 'grid', true, true);
assert.deepEqual(state.list('displays'), ['-scan', 'map']);
assert.deepEqual([state.flag('displays', 'scan', true), state.flag('displays', 'map', false), state.flag('displays', 'new', true)], [false, true, true]);
state.flush();
assert.ok(page.query.endsWith('displays=-scan&displays=map'), page.query);  // 여럿은 같은 이름을 되풀이
const [again] = open('?' + page.query);  // 같은 주소를 새로 열면 같다
assert.deepEqual([again.list('topicsoff'), again.list('displays'), again.get('fill.pak')], [['a/b', 'x,y', '50%'], ['-scan', 'map'], '0.3']);

// 주소에 하나라도 있으면 그 주소만, 없으면 마지막 것
assert.deepEqual([open('', 'view=map&follow=0')[0].get('follow'), open('?', 'view=map')[0].get('view'), open('?view=3d', 'follow=0')[0].get('follow')], ['0', 'map', null]);

// 앱 이름은 남이 준 글: 주소를 깨지 않는다
const [odd, oddPage] = open('?view=3d');
odd.set('fill.a&view=map#', '1');
odd.start();
odd.flush();
assert.deepEqual([open('?' + oddPage.query)[0].get('fill.a&view=map#'), new URLSearchParams(oddPage.query).getAll('view')], ['1', []]);

// 못 쓰는 값
const [bad] = open('?cam3=1,x&cam2=60,1.5,-2&empty=1,,2&topicsoff=&topicsoff=ok');
assert.deepEqual([bad.numbers('cam3'), bad.numbers('cam2'), bad.numbers('empty'), bad.numbers('none'), bad.list('topicsoff')], [null, [60, 1.5, -2], null, null, ['ok']]);
