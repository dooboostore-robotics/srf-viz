// 화면의 보기 상태 하나: 주소의 query 가 주인이다. 새로고침 · 링크 · 다른 브라우저에서 같은 화면이 된다
// 주소는 SWC 의 라우터가 읽고 쓴다 (VizAppBody 가 connect 로 넘긴다). 여기는 무엇을 어떻게 적는지만 안다
//   - 기본값은 적지 않는다. 그래서 주소에 없는 것 = 기본값
//   - 주소에 아무것도 없이 열면 이 브라우저가 마지막에 쓰던 주소 (localStorage 한 칸) 로 연다. 하나라도 있으면 그 주소만 본다
//   - 화면을 읽고 쓰는 쪽 (코어 · 플러그인) 이 물어본 이름만 주소에 남는다. 모르는 이름 (token …) 은 처음 쓸 때 사라진다
//   - 여럿이면 같은 이름을 되풀이한다 (targets=pak&targets=pa23)
//   - 이름은 '무리.무엇' (예: fill.로봇이름) — 무리를 한 번이라도 물어봤으면 그 무리는 모두 남는다 (아직 안 붙은 로봇의 것)
//   - 로봇은 이름으로 적는다 (#id 는 켤 때마다 바뀐다). 같은 이름이 둘이면 둘 다에 먹는다
//   값은 남이 준 글이다: 읽는 쪽이 아는 값인지 보고, HTML 로 넣지 않는다
import type { Router } from '@dooboostore/core-web';

const STORE = 'srf.view';
const SECRET = /token|pin$|pass|secret|password/i;
const EVERY_MS = 400;  // 끌거나 도는 동안 묶어서 쓴다 (브라우저는 replaceState 를 30 초에 100 번쯤에서 막는다)

export class UrlState {
  #values = new Map<string, string[]>();  // 이름 → 값들
  #known = new Set<string>(); #router: Pick<Router, 'getSearchParams' | 'getPathName' | 'replace'> | undefined; #timer: ReturnType<typeof setTimeout> | undefined; #on = false; #written: string | null = null;
  // 라우터가 생긴 뒤 한 번. 이보다 먼저 물으면 모두 기본값이다
  connect(router: Pick<Router, 'getSearchParams' | 'getPathName' | 'replace'>) {
    this.#router = router;
    let params = router.getSearchParams();
    if (!params.size) try { params = new URLSearchParams(localStorage.getItem(STORE) ?? ''); } catch { /* 저장을 막은 브라우저: 기본값 */ }
    for (const name of new Set(params.keys())) this.#values.set(name, params.getAll(name));
  }
  #know(name: string) {
    const root = name.split('.')[0];
    if (SECRET.test(root)) throw new Error(`url_state: secrets do not go into the address (${root})`);
    this.#known.add(root);
  }
  get(name: string): string | null { this.#know(name); return this.#values.get(name)?.[0] ?? null; }  // 없으면 null = 기본값
  // null · '' = 기본값 (주소에서 뺀다)
  set(name: string, value: string | number | null) { this.setList(name, [value ?? '']); }
  // 이름 여럿 (토픽 · 로봇 …)
  list(name: string): string[] { this.#know(name); return (this.#values.get(name) ?? []).filter(Boolean); }
  setList(name: string, items: Iterable<string | number>) {
    const texts = [...items].map(String).filter(Boolean), before = this.list(name);
    if (texts.length === before.length && texts.every((text, i) => text === before[i])) return;
    if (texts.length) this.#values.set(name, texts); else this.#values.delete(name);
    this.#touch();
  }
  // 켬 · 끔 여럿: 기본과 다른 것만 'a' · '-b' (a 를 켰다, b 를 껐다)
  flag(name: string, key: string, standard: boolean): boolean {
    const items = this.list(name);
    return items.includes(key) ? true : items.includes('-' + key) ? false : standard;
  }
  setFlag(name: string, key: string, on: boolean, standard: boolean) {
    const others = this.list(name).filter((item) => item !== key && item !== '-' + key);
    this.setList(name, on === standard ? others : [...others, on ? key : '-' + key]);
  }
  // 숫자 여럿 (카메라 자리). 하나라도 숫자가 아니면 null
  numbers(name: string): number[] | null {
    const text = this.get(name);
    const all = text === null ? [] : text.split(',').map((item) => (item.trim() ? Number(item) : NaN));
    return all.length && all.every(Number.isFinite) ? all : null;
  }
  query(): string {
    const params = new URLSearchParams([...this.#values].filter(([name]) => this.#known.has(name.split('.')[0])).flatMap(([name, texts]) => texts.map((text) => [name, text])));
    return params.toString().replace(/%2C/g, ',').replace(/%2F/g, '/').replace(/%3A/g, ':');  // 읽기 쉽게
  }
  // 플러그인이 다 읽은 뒤부터 주소에 쓴다 (그 전에 쓰면 아직 안 물어본 것이 사라진다)
  start() { this.#on = true; this.#touch(); }
  flush() {
    clearTimeout(this.#timer);
    this.#timer = undefined;
    const query = this.query();
    if (!this.#on || !this.#router || query === this.#written) return;
    this.#written = query;
    // 글로 넘긴다: { searchParams } 로 넘기면 라우터가 이름은 그대로 적는다 (앱 이름의 & 가 주소를 깬다)
    try { this.#router.replace(this.#router.getPathName() + (query && '?' + query)); } catch { /* 너무 자주 — 다음에 */ }
    try { localStorage.setItem(STORE, query); } catch { /* 이 주소만 */ }
  }
  #touch() { if (this.#on) this.#timer ??= setTimeout(() => this.flush(), EVERY_MS); }
}

export const urlState = new UrlState();
globalThis.addEventListener?.('pagehide', () => urlState.flush());  // 바꾸고 바로 새로고침해도 남게
