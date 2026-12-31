// 구멍 채우기 칸 (3D 지도의 "보기" · 지도 패널의 "저장할 때" 가 같이 쓴다) — 값은 노드의 파라미터와 같은 글: "none" · 지름 m · "full"
//   규칙은 C++ core/fill_choice.hpp (Qt · 터미널) 와 같다 (시험: tests/test_fill_choice.mjs)
//   노드의 칸: 칸 = 노드의 값. 여기서 고른 값은 노드가 다시 뜰 때 한 번 노드에 보낸다 (말없이 뒤집히지 않게). 다른 곳에서 노드 값을 바꾸면 그 값을 따른다.
//   불러온 지도의 칸 (full = false): 노드가 없다. value 는 이 화면이 갖는다.
import { say, t, type Said, type Words } from '../utils/i18n.ts';
import { elementOf, select } from './util.ts';

const MAX = 10;  // m
const numeric = (value: string) => Number(value) > 0;
const keyOf = (value: string) => (numeric(value) ? 'small' : value);

// 사람이 적은 지름 → { value } | { error }
export function diameterOf(text: string): { value: string; error?: undefined } | { error: Words } {
  const number = text.trim() ? Number(text) : NaN;
  if (!Number.isFinite(number)) return { error: t('srf-viz.fill_choice.enter_the_diameter_as_a') };
  if (number <= 0) return { error: t('srf-viz.fill_choice.the_diameter_must_be_above') };
  if (number > MAX) return { error: t('srf-viz.fill_choice.the_diameter_may_be_at', MAX) };
  return { value: String(number) };
}

export class FillChoice {
  value = '';    // 지금 값. '' = 노드가 없다
  initial = '';  // 노드가 켜질 때의 값 (설정 파일). '' = 모른다
  picked = '';   // 이 화면에서 고른 값. '' = 안 골랐다
  full = true;   // "전부" 를 고를 수 있다 (카메라가 비었다고 본 공간이 있어야 한다: 노드만)
  // 노드에서 읽은 값 ('' = 없다) → 노드에 보낼 값 ('' = 없다)
  read(now: string, initial = ''): string {
    const changed = Boolean(now && this.picked && now !== this.picked);
    const send = changed && !this.value ? this.picked : '';
    if (changed && !send) this.picked = '';
    this.value = send || now;
    this.initial = initial;
    return send;
  }
  shown() { return this.value; }
  diameter() { return [this.value, this.initial].find(numeric) ?? '0.15'; }
  // [고를 것 (none · small · full), 글]. 노드가 켜질 때의 값에는 그렇다고 적는다
  choices(): [key: string, text: Words][] {
    const list: [string, Words][] = [['none', t('srf-viz.common.none')], ['small', this.full ? t('srf-viz.fill_choice.small_holes_only') : t('srf-viz.fill_choice.diameter')], ...(this.full ? [['full', t('srf-viz.common.all_of_it')] as [string, Words]] : [])];
    return list.map(([key, label]) => [key, this.initial && key === keyOf(this.initial) ? t('srf-viz.fill_choice.from_the_settings_file', key === 'small' ? t((tr) => `${tr(label)} ${this.initial} m`) : label) : label]);
  }
}

// 칸: 고르기 + 지름 (m) + 곁의 글. pick(값) 은 사람이 고른 때만 불린다
export function fillControl(parent: ParentNode, label: Said, title: Said, pick: (value: string) => void) {
  const element = elementOf(parent.ownerDocument!), line = element('label'), list = select(line), metres = element('span'), size = element('input'), note = element('span', 'view-map-note');
  line.prepend(element('span', '', label), ' ');
  say(line, title, 'title');
  size.type = 'text';
  size.inputMode = 'decimal';
  size.style.cssText = 'width:52px;margin:0 3px 0 6px';
  say(size, t('srf-viz.common.diameter_of_the_holes_m'), 'ariaLabel');
  metres.append(size, 'm');
  note.style.cssText = 'display:inline-block;max-width:220px;vertical-align:middle;margin-left:6px';
  line.append(metres, note);
  parent.append(line);
  let drawn = '', wrong: Said = '';
  const chosen = () => {
    const answer = list.value === 'small' ? diameterOf(size.value) : { value: list.value };
    wrong = answer.error ?? '';
    metres.hidden = list.value !== 'small';
    say(note, wrong);
    if (answer.error === undefined) pick(answer.value);
  };
  list.addEventListener('change', chosen);
  size.addEventListener('change', chosen);
  return {
    line,
    busy(on: boolean) { list.disabled = size.disabled = on; if (!on) drawn = ''; },
    render(fill: Pick<FillChoice, 'shown' | 'diameter' | 'choices'>, text: Said = '', help: Said = '') {
      say(note, help, 'title');
      const choices = fill.choices(), value = keyOf(fill.shown()), now = JSON.stringify([choices, fill.shown(), fill.diameter()]);
      if (now !== drawn && !wrong && !list.disabled) {
        drawn = now;
        list.replaceChildren(...choices.map(([key, name]) => say(Object.assign(element('option'), { value: key }), name)));
        list.value = value;
        size.value = fill.diameter();
        metres.hidden = value !== 'small';
      }
      say(note, wrong || text);
    },
    reset() { wrong = drawn = ''; },
  };
}
