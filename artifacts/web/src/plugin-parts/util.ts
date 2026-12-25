import { tr } from '../utils/i18n.ts';
import type { SwcAppInterface } from '@dooboostore/simple-web-component';

export function element<K extends keyof HTMLElementTagNameMap>(tag: K, className = '', text = ''): HTMLElementTagNameMap[K] {
  const node = document.createElement(tag);
  if (className) node.className = className;
  if (text) node.textContent = text;
  return node;
}

export function row(parent: ParentNode, label: string) {
  const wrapper = element('div', 'field');
  const left = element('label', '', label);
  const right = element('div', 'value', '-');
  wrapper.append(left, right);
  parent.append(wrapper);
  return right;
}

export function button(parent: ParentNode, label: string, onClick: (event: MouseEvent) => unknown, className = '') {
  const node = element('button', className, label);
  node.type = 'button';
  node.addEventListener('click', onClick);
  parent.append(node);
  return node;
}

export function buttonRow(parent: ParentNode) {
  const wrapper = element('div', 'btn-row');
  parent.append(wrapper);
  return wrapper;
}

type Choice = string | number | { value: string | number; label: string };
export function select(parent: ParentNode, options: readonly Choice[] = []) {
  const node = element('select');
  for (const option of options) {
    const { value, label } = typeof option === 'object' ? option : { value: option, label: option };
    const item = document.createElement('option');
    item.value = String(value);
    item.textContent = String(label);
    node.append(item);
  }
  parent.append(node);
  return node;
}

export function input(parent: ParentNode, placeholder = '') {
  const node = element('input');
  node.placeholder = placeholder;
  parent.append(node);
  return node;
}

// 점 묶음 그리는 모양 고르기 (RViz PointCloud2 의 Style · Size (m)): { style, boxSize, minPoints } 를 points3d.ts 의 drawPoints 에 넘긴다. 주소의 name=Style,크기 (Voxels 는 Voxels,크기,최소 점 수) 에 남는다.
//   Boxes = 크기를 점에서 찾거나 적는다 · Voxels = 고른 크기의 칸 (Boxes 와 크기를 따로 기억한다), 점이 Min points 개 이상인 칸만, 칸마다 테두리
//   actual(m, 무엇): 실제로 쓴 칸 — Boxes 는 자동일 때 빈 칸 안내 글로, Voxels 는 고른 것보다 커졌을 때만 Size 옆에 (무엇 = 점 묶음마다) · disable(말, 까닭): 지금 못 고르는 Style 을 흐리게, 까닭을 옆에 ('' = 다시 고를 수 있다)
//   tell(글): 지금 Style 의 형편을 옆에 (받는 중 40 % …)
//   styles: 고를 말들 — 첫째가 처음 값 (points3d.ts 가 모르는 말은 부른 쪽이 직접 그린다, 예: 'Mesh')
const VOXEL_SIZES = [0.02, 0.05, 0.1, 0.2], VOXEL_SIZE = 0.05;  // m — Qt 의 point_cloud_view.cpp 와 같다
export interface PointStyle {
  style: string;
  boxSize: number;
  minPoints: number;
  tell(text: string): void;
  disable(name: string, reason: string): void;
  actual(metres: number, what: string): void;
}
export function pointStyle(parent: ParentNode, name: string, styles: readonly string[] = ['Points', 'Boxes', 'Voxels']): PointStyle {
  const choice = { style: styles[0], boxSize: 0, minPoints: 1 };
  const router = document.querySelector<HTMLElement & SwcAppInterface>('#app')!.router!;
  const [kept, edge, least] = router.getSearchParams().getAll(name);
  if (styles.includes(kept)) choice.style = kept;
  const pointsOf = (text: string) => Math.min(1000, Math.max(1, Math.round(Number(text)) || 1));
  const voxel = kept === 'Voxels' ? { size: VOXEL_SIZES.includes(Number(edge)) ? Number(edge) : VOXEL_SIZE, minPoints: pointsOf(least) } : { size: VOXEL_SIZE, minPoints: 1 };
  const boxEdge = kept !== 'Voxels' && Number(edge) > 0 && Number(edge) <= 1 ? Number(edge) : 0;
  const wrapper = element('span');
  wrapper.style.cssText = 'display:inline-flex;align-items:center;gap:6px';
  const style = select(wrapper, styles);
  style.title = tr('How the same data is drawn. Points: dots. Boxes: boxes that fill the gaps, so surfaces look closed. Voxels: a grid from the origin of the map, one cube for each cell with points in it, in their mean color. Points only tell where something is: a place without them may be free or never seen.');
  style.setAttribute('aria-label', tr('Style'));
  style.value = choice.style;
  const sizeLabel = element('label', '', `${tr('Size (m)')} `);
  sizeLabel.title = tr('Edge of a box. Empty: automatic, the smallest that leaves no gaps between the points');
  style.style.width = '96px';  // 까닭이 붙은 긴 줄이 칸을 넓히지 않게
  const note = element('span', 'view-map-note');
  note.style.maxWidth = '250px';
  const size = input(sizeLabel, tr('auto'));
  Object.assign(size, { type: 'number', min: '0.005', max: '1', step: '0.005', value: String(boxEdge || '') });
  size.style.width = '92px';
  const voxelLabel = element('label', '', `${tr('Size')} `);
  voxelLabel.title = tr('Edge of a cell');
  const voxelSize = select(voxelLabel, VOXEL_SIZES.map((m) => ({ value: m, label: `${Math.round(m * 100)} cm` })));
  voxelSize.value = String(voxel.size);
  const leastLabel = element('label', '', `${tr('Min points')} `);
  leastLabel.title = tr('Draws only cells with at least this many points. Removes lone noise; too high also removes real surfaces with few points');
  const minPoints = input(leastLabel);
  Object.assign(minPoints, { type: 'number', min: '1', max: '1000', step: '1', value: String(voxel.minPoints) });
  minPoints.style.width = '64px';
  wrapper.prepend(document.createTextNode(tr('Style')));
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
  const reasons = new Map<string, string>();
  let told = '';
  const explain = () => { note.textContent = reasons.get(choice.style) || told; };
  style.addEventListener('change', explain);
  const disable = (name: string, reason: string) => {
    if ((reasons.get(name) ?? '') === reason) return;
    reasons.set(name, reason);
    const option = [...style.options].find((item) => item.value === name)!;
    option.disabled = Boolean(reason);
    option.textContent = reason ? `${name} — ${reason}` : name;
    explain();
  };
  const grown = new Map<string, number>();  // 점 묶음마다: 면이 너무 많아 고른 것보다 키운 칸
  const actual = (m: number, what: string) => {
    if (choice.style === 'Voxels') {
      grown.set(what, m > choice.boxSize * 1.01 ? m : 0);
      const most = Math.max(...grown.values()), text = most ? `${tr('Size (drawn at %s cm, too many faces)', Math.round(most * 100))} ` : `${tr('Size')} `;
      const title = voxelLabel.firstChild as Text;
      if (title.data !== text) title.data = text;
      return;
    }
    const text = tr('auto %s', +m.toFixed(3));
    if (size.placeholder !== text) size.placeholder = text;
  };
  return Object.assign(choice, { tell(text: string) { if (text !== told) { told = text; explain(); } }, disable, actual });
}

export function parseFields(text: string | null | undefined): Map<string, string> {
  const values = new Map<string, string>();
  for (const part of String(text || '').split(';')) {
    const equals = part.indexOf('=');
    if (equals > 0) values.set(part.slice(0, equals), part.slice(equals + 1));
  }
  return values;
}

export function setLevel(node: HTMLElement, text: string, level = '') {
  node.textContent = text;
  // nowrap 등 다른 클래스를 지우지 않고 레벨 클래스만 교체한다.
  node.classList.add('value');
  node.classList.remove('ok', 'warn', 'bad');
  if (level) node.classList.add(level);
}

export function number(value: unknown, digits = 3): string {
  const parsed = Number(value);
  return Number.isFinite(parsed) ? parsed.toFixed(digits) : '-';
}

// 숫자 입력 다이얼로그 (클릭 → 확인). const open = numberDialog(panelBody); const v = await open('제목', 지금값) — 취소면 null
export function numberDialog(parent: ParentNode) {
  const editDialog = document.createElement('dialog');
  editDialog.className = 'edit-dialog';
  const editForm = document.createElement('form');
  const editTitle = document.createElement('div');
  editTitle.className = 'edit-title';
  const editCurrent = document.createElement('div');
  editCurrent.className = 'edit-current';
  const editLabel = document.createElement('label');
  const editCaption = document.createElement('span');
  editCaption.textContent = tr('New value');
  const editInput = document.createElement('input');
  editInput.type = 'number';
  editInput.step = 'any';
  editInput.required = true;
  editLabel.append(editCaption, editInput);
  const editButtons = document.createElement('div');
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
  const cancelEdit = document.createElement('button');
  cancelEdit.type = 'button';
  cancelEdit.textContent = tr('Cancel');
  cancelEdit.addEventListener('click', () => finishEdit(null));
  const applyEdit = document.createElement('button');
  applyEdit.type = 'button';
  applyEdit.className = 'primary';
  applyEdit.textContent = tr('OK');
  applyEdit.addEventListener('click', () => editForm.requestSubmit());
  editButtons.append(cancelEdit, applyEdit);

  return (caption: string, value: number | string) => new Promise<number | null>((resolve) => {
    editResolve = resolve;
    editTitle.textContent = caption;
    editCurrent.textContent = tr('Current value: %s', value);
    editCaption.textContent = tr('New value');
    editInput.step = 'any';
    editInput.value = String(value);
    editDialog.showModal();
    editInput.focus();
    editInput.select();
  });
}
