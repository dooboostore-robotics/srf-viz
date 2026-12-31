import { say, t, type Said } from '../utils/i18n.ts';
import type { SwcAppInterface } from '@dooboostore/simple-web-component';

/** const element = elementOf(host.window.document); element('div', 'field', '글') */
export const elementOf = (document: Document) => <K extends keyof HTMLElementTagNameMap>(tag: K, className = '', text: Said = ''): HTMLElementTagNameMap[K] => {
  const node = document.createElement(tag);
  if (className) node.className = className;
  if (text) say(node, text);
  return node;
};
const inside = (parent: ParentNode) => elementOf(parent.ownerDocument!);
/** 옮기는 중: 모두 elementOf 로 바꾸면 없앤다 */
export const element = elementOf(document);

export function row(parent: ParentNode, label: Said) {
  const element = inside(parent);
  const wrapper = element('div', 'field');
  const left = element('label', '', label);
  const right = element('div', 'value', '-');
  wrapper.append(left, right);
  parent.append(wrapper);
  return right;
}

export function button(parent: ParentNode, label: Said, onClick: (event: MouseEvent) => unknown, className = '') {
  const node = inside(parent)('button', className, label);
  node.type = 'button';
  node.addEventListener('click', onClick);
  parent.append(node);
  return node;
}

export function buttonRow(parent: ParentNode) {
  const wrapper = inside(parent)('div', 'btn-row');
  parent.append(wrapper);
  return wrapper;
}

type Choice = string | number | { value: string | number; label: Said | number };
export function select(parent: ParentNode, options: readonly Choice[] = []) {
  const element = inside(parent), node = element('select');
  for (const option of options) {
    const { value, label } = typeof option === 'object' ? option : { value: option, label: option };
    const item = element('option');
    item.value = String(value);
    say(item, typeof label === 'number' ? String(label) : label);
    node.append(item);
  }
  parent.append(node);
  return node;
}

export function input(parent: ParentNode, placeholder: Said = '') {
  const node = inside(parent)('input');
  say(node, placeholder, 'placeholder');
  parent.append(node);
  return node;
}

// 점 묶음 그리는 모양 고르기 (RViz PointCloud2 의 Style · Size (m)): { style, boxSize, minPoints } 를 points3d.ts 의 drawPoints 에 넘긴다. 주소의 name=Style,크기 (Voxels 는 Voxels,크기,최소 점 수) 에 남는다.
//   Boxes = 크기를 점에서 찾거나 적는다 · Voxels = 고른 크기의 칸 (Boxes 와 크기를 따로 기억한다), 점이 Min points 개 이상인 칸만, 칸마다 테두리
//   actual(m, 무엇): 실제로 쓴 칸 — Boxes 는 자동일 때 빈 칸 안내 글로, Voxels 는 고른 것보다 커졌을 때만 Size 옆에 (무엇 = 점 묶음마다) · disable(말, 까닭): 지금 못 고르는 Style 을 흐리게, 까닭을 옆에 ('' = 다시 고를 수 있다)
//   tell(글): 지금 Style 의 형편을 옆에 (받는 중 40 % …)
//   styles: 고를 말들 — 첫째가 처음 값 (points3d.ts 가 모르는 말은 부른 쪽이 직접 그린다, 예: 'Mesh')
const VOXEL_SIZES = [0.02, 0.05, 0.1, 0.2], VOXEL_SIZE = 0.05;  // m — Qt 의 point_style.cpp 와 같다
export interface PointStyle {
  style: string;
  boxSize: number;
  minPoints: number;
  tell(text: Said): void;
  disable(name: string, reason: Said): void;
  actual(metres: number, what: string): void;
}
export function pointStyle(parent: ParentNode, name: string, styles: readonly string[] = ['Points', 'Boxes', 'Voxels']): PointStyle {
  const element = inside(parent), choice = { style: styles[0], boxSize: 0, minPoints: 1 };
  const router = parent.ownerDocument!.querySelector<HTMLElement & SwcAppInterface>('#app')!.router!;
  const [kept, edge, least] = router.getSearchParams().getAll(name);
  if (styles.includes(kept)) choice.style = kept;
  const pointsOf = (text: string) => Math.min(1000, Math.max(1, Math.round(Number(text)) || 1));
  const voxel = kept === 'Voxels' ? { size: VOXEL_SIZES.includes(Number(edge)) ? Number(edge) : VOXEL_SIZE, minPoints: pointsOf(least) } : { size: VOXEL_SIZE, minPoints: 1 };
  const boxEdge = kept !== 'Voxels' && Number(edge) > 0 && Number(edge) <= 1 ? Number(edge) : 0;
  const wrapper = element('span');
  wrapper.style.cssText = 'display:inline-flex;align-items:center;gap:6px';
  const style = select(wrapper, styles);
  say(style, t('srf-viz.common.how_the_same_data_is'), 'title');
  say(style, t('srf-viz.common.style'), 'ariaLabel');
  style.value = choice.style;
  const sizeLabel = element('label');
  sizeLabel.append(element('span', '', t('srf-viz.common.size_m')), ' ');
  say(sizeLabel, t('srf-viz.util.edge_of_a_box_empty'), 'title');
  style.style.width = '96px';  // 까닭이 붙은 긴 줄이 칸을 넓히지 않게
  const note = element('span', 'view-map-note');
  note.style.maxWidth = '250px';
  const size = input(sizeLabel, t('srf-viz.common.auto'));
  Object.assign(size, { type: 'number', min: '0.005', max: '1', step: '0.005', value: String(boxEdge || '') });
  size.style.width = '92px';
  const voxelLabel = element('label'), voxelTitle = element('span', '', t('srf-viz.common.size'));
  voxelLabel.append(voxelTitle, ' ');
  say(voxelLabel, t('srf-viz.common.edge_of_a_cell'), 'title');
  const voxelSize = select(voxelLabel, VOXEL_SIZES.map((m) => ({ value: m, label: `${Math.round(m * 100)} cm` })));
  voxelSize.value = String(voxel.size);
  const leastLabel = element('label');
  leastLabel.append(element('span', '', t('srf-viz.common.min_points')), ' ');
  say(leastLabel, t('srf-viz.common.draws_only_cells_with_at'), 'title');
  const minPoints = input(leastLabel);
  Object.assign(minPoints, { type: 'number', min: '1', max: '1000', step: '1', value: String(voxel.minPoints) });
  minPoints.style.width = '64px';
  wrapper.prepend(element('span', '', t('srf-viz.common.style')));
  wrapper.append(sizeLabel, voxelLabel, leastLabel, note);
  parent.append(wrapper);
  const apply = () => {
    choice.style = style.value;
    const voxels = choice.style === 'Voxels';
    minPoints.value = String(pointsOf(minPoints.value));
    choice.boxSize = voxels ? Number(voxelSize.value) : Math.max(0, Number(size.value) || 0);
    choice.minPoints = voxels ? Number(minPoints.value) : 1;
    sizeLabel.hidden = choice.style !== 'Boxes';
    voxelLabel.hidden = leastLabel.hidden = !voxels;
    const chosen = voxels ? [choice.style, ...(choice.minPoints > 1 ? [choice.boxSize, choice.minPoints] : choice.boxSize === VOXEL_SIZE ? [] : [choice.boxSize])]
      : choice.boxSize ? [choice.style, choice.boxSize] : choice.style === styles[0] ? [] : [choice.style];
    router.replaceUpsertSearchParam({ [name]: chosen.map(String) });
  };
  for (const control of [style, size, voxelSize, minPoints]) control.addEventListener('change', apply);
  apply();
  const reasons = new Map<string, Said>();
  let told: Said = '';
  const explain = () => { say(note, reasons.get(choice.style) || told); };
  style.addEventListener('change', explain);
  const disable = (name: string, reason: Said) => {
    reasons.set(name, reason);
    const option = [...style.options].find((item) => item.value === name)!;
    option.disabled = Boolean(reason);
    say(option, reason ? t((tr) => `${name} — ${tr(reason)}`) : name);
    explain();
  };
  const grown = new Map<string, number>();  // 점 묶음마다: 면이 너무 많아 고른 것보다 키운 칸
  const actual = (m: number, what: string) => {
    if (choice.style === 'Voxels') {
      grown.set(what, m > choice.boxSize * 1.01 ? m : 0);
      const most = Math.max(...grown.values());
      say(voxelTitle, most ? t('srf-viz.util.size_drawn_at_cm_too', Math.round(most * 100)) : t('srf-viz.common.size'));
      return;
    }
    say(size, t('srf-viz.util.auto', +m.toFixed(3)), 'placeholder');
  };
  return Object.assign(choice, { tell(text: Said) { told = text; explain(); }, disable, actual });
}

export function parseFields(text: string | null | undefined): Map<string, string> {
  const values = new Map<string, string>();
  for (const part of String(text || '').split(';')) {
    const equals = part.indexOf('=');
    if (equals > 0) values.set(part.slice(0, equals), part.slice(equals + 1));
  }
  return values;
}

export function setLevel(node: HTMLElement, text: Said, level = '') {
  say(node, text);
  // nowrap 등 다른 클래스를 지우지 않고 레벨 클래스만 교체한다.
  node.classList.add('value');
  node.classList.remove('ok', 'warn', 'bad');
  if (level) node.classList.add(level);
}

// 0.2 m (blue) … 3.0 m (red), 256 colors
const DEPTH_COLORS = new Uint8Array(256 * 3);
for (let i = 0; i < 256; ++i)
  for (let channel = 0; channel < 3; ++channel) DEPTH_COLORS[i * 3 + channel] = Math.round(Math.max(0, Math.min(1, 1.5 - Math.abs(4 * i / 255 - (3 - channel)))) * 255);

/** Draws a depth image (16UC1 in mm, zlib-compressed or not) on the canvas: 0.2 m blue → 3.0 m red, not measured = black. everyOther: only one pixel of 2 × 2. Rejects what it cannot read */
export async function drawDepth(canvas: HTMLCanvasElement, { width, height, data, encoding }: SrfViz.Messages[17], everyOther = false) {
  if (encoding === '16UC1;zlib') data = new Uint8Array(await new Response(new Blob([data]).stream().pipeThrough(new DecompressionStream('deflate'))).arrayBuffer());  // so it comes over the wire (srf topic_codec)
  else if (encoding !== '16UC1') throw new Error(encoding);
  if (canvas.width !== width || canvas.height !== height) canvas.width = width, canvas.height = height;
  const context = canvas.getContext('2d')!, image = context.createImageData(width, height);
  for (let i = 0; i < width * height; ++i) {
    const out = i * 4;
    image.data[out + 3] = 255;
    if (everyOther && (((i % width) & 1) !== 0 || (((i / width) | 0) & 1) !== 0)) continue;
    const mm = data[i * 2] | (data[i * 2 + 1] << 8);
    if (mm === 0) continue;
    const c = Math.round(Math.max(0, Math.min(1, (mm / 1000 - 0.2) / 2.8)) * 255) * 3;
    image.data[out] = DEPTH_COLORS[c], image.data[out + 1] = DEPTH_COLORS[c + 1], image.data[out + 2] = DEPTH_COLORS[c + 2];
  }
  context.putImageData(image, 0, 0);
}

export function number(value: unknown, digits = 3): string {
  const parsed = Number(value);
  return Number.isFinite(parsed) ? parsed.toFixed(digits) : '-';
}

// 숫자 입력 다이얼로그 (클릭 → 확인). const open = numberDialog(panelBody); const v = await open('제목', 지금값) — 취소면 null
export function numberDialog(parent: ParentNode) {
  const element = inside(parent);
  const editDialog = element('dialog');
  editDialog.className = 'edit-dialog';
  const editForm = element('form');
  const editTitle = element('div');
  editTitle.className = 'edit-title';
  const editCurrent = element('div');
  editCurrent.className = 'edit-current';
  const editLabel = element('label');
  const editCaption = element('span');
  say(editCaption, t('srf-viz.util.new_value'));
  const editInput = element('input');
  editInput.type = 'number';
  editInput.step = 'any';
  editInput.required = true;
  editLabel.append(editCaption, editInput);
  const editButtons = element('div');
  editButtons.className = 'btn-row';
  editForm.append(editTitle, editCurrent, editLabel, editButtons);
  editDialog.append(editForm);
  parent.append(editDialog);

  let editResolve: ((value: number | null) => void) | null = null;
  const finishEdit = (value: number | null) => {
    if (!editResolve) return;
    const resolve = editResolve;
    editResolve = null;
    if (editDialog.open) editDialog.close();
    resolve(value);
  };
  editForm.addEventListener('submit', (event) => {
    event.preventDefault();
    const value = Number(editInput.value);
    if (!Number.isFinite(value)) {
      editInput.reportValidity();
      return;
    }
    finishEdit(value);
  });
  editDialog.addEventListener('cancel', (event) => {
    event.preventDefault();
    finishEdit(null);
  });
  editDialog.addEventListener('close', () => finishEdit(null));
  const cancelEdit = element('button');
  cancelEdit.type = 'button';
  say(cancelEdit, t('srf-viz.util.cancel'));
  cancelEdit.addEventListener('click', () => finishEdit(null));
  const applyEdit = element('button');
  applyEdit.type = 'button';
  applyEdit.className = 'primary';
  say(applyEdit, t('srf-viz.common.ok'));
  applyEdit.addEventListener('click', () => editForm.requestSubmit());
  editButtons.append(cancelEdit, applyEdit);

  return (caption: Said, value: number | string) => new Promise<number | null>((resolve) => {
    editResolve = resolve;
    say(editTitle, caption);
    say(editCurrent, t('srf-viz.util.current_value', value));
    say(editCaption, t('srf-viz.util.new_value'));
    editInput.step = 'any';
    editInput.value = String(value);
    editDialog.showModal();
    editInput.focus();
    editInput.select();
  });
}
