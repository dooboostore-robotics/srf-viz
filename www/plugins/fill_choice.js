// 구멍 채우기 칸 (3D 지도의 "보기" · SLAM / Map 의 "저장할 때" 가 같이 쓴다) — 값은 노드의 파라미터와 같은 글: "none" · 지름 m · "full"
//   규칙은 C++ core/fill_choice.hpp (Qt · 터미널) 와 같다 (시험: tests/test_fill_choice.mjs)
//   노드가 있으면 칸 = 노드의 값. 없으면 이 화면에서만: 고른 것, 안 골랐으면 저장된 그대로.
//   여기서 고른 값은 노드가 새로 생길 때 한 번 노드에 보낸다 (말없이 뒤집히지 않게). 다른 곳에서 노드 값을 바꾸면 그 값을 따른다.
import { element, select } from './util.js';

const MAX = 10;  // m: 채운 조각에 적혀 오는 지름의 끝 (mesh3d.js holeAlpha)
const numeric = (value) => Number(value) > 0;
const keyOf = (value) => (numeric(value) ? 'small' : value);

// 사람이 적은 지름 → { value } | { error }
export function diameterOf(text) {
  const number = text.trim() ? Number(text) : NaN;
  if (!Number.isFinite(number)) return { error: '지름을 숫자로 적는다 (m, 예: 0.15)' };
  if (number <= 0) return { error: '지름은 0 보다 커야 한다 — 안 채우려면 "없음"' };
  if (number > MAX) return { error: `지름은 ${MAX} m 까지 — 더 큰 구멍까지면 "전부"` };
  return { value: String(number) };
}
const count = (n) => (n >= 1e4 ? `${Math.round(n / 1e4)}만` : String(n));

export class FillChoice {
  node = '';     // 노드의 값. '' = 노드가 없다
  initial = '';  // 노드가 켜질 때의 값 (설정 파일). '' = 모른다
  picked = '';   // 이 화면에서 고른 값. '' = 안 골랐다
  opened = '';   // 주소가 말한 값: 노드가 없을 때의 보기에만 쓴다 (링크를 열었다고 로봇의 값을 바꾸지 않는다)
  saved = {};    // 불러온 지도: { filled: 채운 면이 있나 (undefined = 모른다), value: 저장할 때의 값 ('' = 안 적혀 있다) }
  sizes = false; // 불러온 채운 면에 구멍의 지름이 적혀 있다
  // 노드에서 읽은 값 ('' = 없다) → 노드에 보낼 값 ('' = 없다)
  read(value, initial = '') {
    const changed = value && this.picked && value !== this.picked;
    const send = changed && !this.node ? this.picked : '';
    if (changed && !send) this.picked = '';
    this.node = send || value;
    this.initial = initial;
    return send;
  }
  shown() {
    if (this.node) return this.node;
    if (this.saved.filled === false) return 'none';
    const saved = this.saved.value || 'full', want = this.picked || this.opened || saved;
    if (want === 'full') return saved;  // 저장된 것보다 더 보일 수는 없다
    return numeric(want) && want !== saved && !this.sizes ? 'none' : want;
  }
  // 불러온 지도의 채운 조각을 이 지름 (m) 까지 그린다
  limit() {
    const value = this.shown();
    if (value === 'none' || value === 'full') return value === 'full' ? Infinity : 0;
    if (numeric(this.saved.value) && Number(value) >= Number(this.saved.value)) return Infinity;  // 저장된 그대로
    return this.sizes ? Number(value) : 0;
  }
  diameter() { return [this.shown(), this.node ? this.initial : this.saved.value].find(numeric) ?? '0.15'; }
  // [고를 것 (none · small · full), 글]. 본래 값 (노드: 설정 파일, 불러온 지도: 저장된 값) 에는 그렇다고 적는다
  choices() {
    if (!this.node && this.saved.filled === false) return [['none', '채운 면 없이 저장됨']];
    const from = this.node ? this.initial : this.saved.value, word = this.node ? '설정 파일 값' : '저장된 값';
    const list = [['none', '없음'], ['small', '작은 구멍만'], ['full', '전부']];
    return list.filter(([key]) => this.node || (key === 'small' ? this.sizes || numeric(from) : key === 'none' || !numeric(from))).map(([key, label]) => {
      if (from && key === keyOf(from)) return [key, `${label} (${word}${key === 'small' ? ` ${from} m` : ''})`];
      return [key, key === 'full' && !this.node && this.saved.filled ? `${label} (저장된 그대로)` : label];
    });
  }
  // 칸 곁의 짧은 글: 불러온 지도의 채운 면. filled · triangles = 받은 면의 수 (0 = 아직 안 받았다)
  facesText(filled = 0, triangles = 0) {
    const whose = this.node ? '불러온 지도 ' : '';  // 노드가 있으면 선택지는 노드의 것이라 누구 것인지 적는다
    if (this.saved.filled === false) return this.node ? `${whose}채운 면 없음` : '';
    return this.saved.filled && filled ? `${whose}채운 면 ${count(filled)} / ${count(triangles)}` : '';
  }
  // 도움말: 불러온 지도가 무엇으로 저장됐나
  savedText() {
    const { filled, value } = this.saved;
    if (filled === undefined) return '';
    const how = !filled ? '채운 면 없이' : numeric(value) ? `${value} m 까지 채워서` : value === 'full' ? '전부 채워서' : '채워서';
    return `불러온 지도는 ${how} 저장됐다${value ? '' : ' (채운 값은 지도에 적혀 있지 않다)'}`;
  }
}

// 칸: 고르기 + 지름 (m) + 곁의 글. pick(값) 은 사람이 고른 때만 불린다
export function fillControl(parent, label, title, pick) {
  const line = element('label', '', `${label} `), list = select(line), metres = element('span'), size = element('input'), note = element('span', 'view-map-note');
  line.title = title;
  size.type = 'text';
  size.inputMode = 'decimal';
  size.style.cssText = 'width:52px;margin:0 3px 0 6px';
  size.setAttribute('aria-label', '구멍의 지름 (m)');
  metres.append(size, 'm');
  note.style.cssText = 'display:inline-block;max-width:220px;vertical-align:middle;margin-left:6px';
  line.append(metres, note);
  parent.append(line);
  let drawn = '', wrong = '';
  const chosen = () => {
    const answer = list.value === 'small' ? diameterOf(size.value) : { value: list.value };
    wrong = answer.error ?? '';
    metres.hidden = list.value !== 'small';
    note.textContent = wrong;
    if (!wrong) pick(answer.value);
  };
  list.addEventListener('change', chosen);
  size.addEventListener('change', chosen);
  return {
    line,
    busy(on) { list.disabled = size.disabled = on; if (!on) drawn = ''; },
    render(fill, text = '', help = '') {
      note.title = help;
      const choices = fill.choices(), value = keyOf(fill.shown()), now = JSON.stringify([choices, fill.shown(), fill.diameter()]);
      if (now !== drawn && !wrong && !list.disabled) {
        drawn = now;
        list.replaceChildren(...choices.map(([key, name]) => new Option(name, key)));
        list.value = value;
        size.value = fill.diameter();
        metres.hidden = value !== 'small';
      }
      note.textContent = wrong || text;
    },
    reset() { wrong = drawn = ''; },
  };
}
