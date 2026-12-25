// www/i18n.js 시험 (node): 언어 고르기, 값 넣기, 머리줄의 EN | KO
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';

// 브라우저 대신: 주소 · 다시 열기 · 단추
let reloads = 0;
globalThis.location = { search: '?view=3d', pathname: '/', reload: () => { ++reloads; } };
globalThis.history = { replaceState: (_, __, address) => { location.search = address.slice(1); } };
Object.defineProperty(globalThis, 'navigator', { value: { language: 'en-US' } });
globalThis.document = { createElement: () => ({ attributes: {}, setAttribute(name, value) { this.attributes[name] = value; }, addEventListener(_, act) { this.click = act; } }) };
globalThis.fetch = async (path) => ({ json: async () => JSON.parse(readFileSync(new URL('..' + path, import.meta.url))) });
const { fill, languageButtons, pickLanguage, tr } = await import('../www/i18n.js');
const { urlState } = await import('../www/url_state.js');

assert.deepEqual(['ko', 'en', '', 'fr', 'toString'].map((chosen) => pickLanguage(chosen, 'ko-KR')), ['ko', 'en', 'ko', 'ko', 'ko']);
assert.equal(pickLanguage('', 'fr-FR'), 'en');
assert.equal(tr('Files: %d of %s', 3, 'a'), 'Files: 3 of a');
assert.equal(tr('100 %'), '100 %');
assert.equal(fill('%2$s: %1$s 100%%', ['a', '$&']), '$&: a 100%');

const buttons = (make) => { const all = []; make({ append: (one) => all.push(one) }); return all; };
const pressed = (all) => all.map((one) => one.textContent + ' ' + one.attributes['aria-pressed']);
urlState.get('view');
urlState.start();
const english = buttons(languageButtons);
assert.deepEqual(pressed(english), ['EN true', 'KO false']);
assert.equal(tr('Displays'), 'Displays');
english[0].click();  // 이미 고른 것
assert.equal(reloads, 0);
english[1].click();
assert.deepEqual([location.search, reloads], ['?view=3d&lang=ko', 1]);

const korean = await import('../www/i18n.js?reloaded');  // 다시 연 화면
assert.equal(korean.tr('Displays'), JSON.parse(readFileSync(new URL('../lang/ko.json', import.meta.url))).Displays);
assert.notEqual(korean.tr('Displays'), 'Displays');
const again = buttons(korean.languageButtons);
assert.deepEqual(pressed(again), ['EN false', 'KO true']);
again[0].click();  // 브라우저의 언어면 주소에서 뺀다
assert.deepEqual([location.search, reloads], ['?view=3d', 2]);
console.log('ok');
process.exit(0);  // url_state 의 미룬 쓰기를 기다리지 않는다
