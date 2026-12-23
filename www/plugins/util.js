import { urlState } from '../url_state.js';

export function element(tag, className = '', text = '') {
  const node = document.createElement(tag);
  if (className) node.className = className;
  if (text) node.textContent = text;
  return node;
}

export function row(parent, label) {
  const wrapper = element('div', 'field');
  const left = element('label', '', label);
  const right = element('div', 'value', '-');
  wrapper.append(left, right);
  parent.append(wrapper);
  return right;
}

export function button(parent, label, onClick, className = '') {
  const node = element('button', className, label);
  node.type = 'button';
  node.addEventListener('click', onClick);
  parent.append(node);
  return node;
}

export function buttonRow(parent) {
  const wrapper = element('div', 'btn-row');
  parent.append(wrapper);
  return wrapper;
}

export function select(parent, options = []) {
  const node = element('select');
  for (const option of options) {
    const item = document.createElement('option');
    item.value = option.value ?? option;
    item.textContent = option.label ?? option;
    node.append(item);
  }
  parent.append(node);
  return node;
}

export function input(parent, placeholder = '') {
  const node = element('input');
  node.placeholder = placeholder;
  parent.append(node);
  return node;
}

// 점 묶음 그리는 모양 고르기 (RViz PointCloud2 의 Style · Size (m)): { style, boxSize } 를 points3d.js 의 drawPoints 에 넘긴다. 주소의 name=Style,크기 에 남는다.
//   actual(m): 자동일 때 실제로 쓴 칸을 빈 칸 안내 글로 보인다 · disable(말, 까닭): 지금 못 고르는 Style 을 흐리게, 까닭을 옆에 ('' = 다시 고를 수 있다)
//   styles: 고를 말들 — 첫째가 처음 값 (points3d.js 가 모르는 말은 부른 쪽이 직접 그린다, 예: 'Mesh')
export function pointStyle(parent, name, styles = ['Points', 'Boxes']) {
  const choice = { style: styles[0], boxSize: 0 };
  const [kept, edge] = urlState.list(name);
  if (styles.includes(kept)) choice.style = kept;
  if (Number(edge) > 0 && Number(edge) <= 1) choice.boxSize = Number(edge);
  const wrapper = element('span');
  wrapper.style.cssText = 'display:inline-flex;align-items:center;gap:6px';
  const style = select(wrapper, styles);
  style.title = '그리는 모양 — Points = 점, Boxes = 칸을 꽉 채운 상자 (면처럼 보인다). 데이터는 같다';
  style.setAttribute('aria-label', 'Style');
  style.value = choice.style;
  const sizeLabel = element('label', '', 'Size (m) ');
  sizeLabel.title = '상자 한 변. 비우면 자동 — 점 사이가 벌어지지 않는 가장 작은 칸을 찾는다';
  style.style.width = '96px';  // 까닭이 붙은 긴 줄이 칸을 넓히지 않게
  const note = element('span', 'view-map-note');
  note.style.maxWidth = '250px';
  const size = input(sizeLabel, '자동');
  Object.assign(size, { type: 'number', min: '0.005', max: '1', step: '0.005', value: choice.boxSize || '' });
  size.style.width = '92px';
  wrapper.prepend(document.createTextNode('Style'));
  wrapper.append(sizeLabel, note);
  parent.append(wrapper);
  const apply = () => {
    choice.style = style.value;
    choice.boxSize = Math.max(0, Number(size.value) || 0);
    sizeLabel.hidden = choice.style !== 'Boxes';
    urlState.setList(name, choice.boxSize ? [choice.style, choice.boxSize] : choice.style === styles[0] ? [] : [choice.style]);
  };
  style.addEventListener('change', apply);
  size.addEventListener('change', apply);
  sizeLabel.hidden = choice.style !== 'Boxes';
  const reasons = new Map();
  const explain = () => { note.textContent = reasons.get(choice.style) || ''; };
  style.addEventListener('change', explain);
  choice.disable = (name, reason) => {
    if ((reasons.get(name) ?? '') === reason) return;
    reasons.set(name, reason);
    const option = [...style.options].find((item) => item.value === name);
    option.disabled = Boolean(reason);
    option.textContent = reason ? `${name} — ${reason}` : name;
    explain();
  };
  choice.actual = (m) => { const text = `자동 ${+m.toFixed(3)}`; if (size.placeholder !== text) size.placeholder = text; };
  return choice;
}

export function parseFields(text) {
  const values = new Map();
  for (const part of String(text || '').split(';')) {
    const equals = part.indexOf('=');
    if (equals > 0) values.set(part.slice(0, equals), part.slice(equals + 1));
  }
  return values;
}

export function setLevel(node, text, level = '') {
  node.textContent = text;
  // nowrap 등 다른 클래스를 지우지 않고 레벨 클래스만 교체한다.
  node.classList.add('value');
  node.classList.remove('ok', 'warn', 'bad');
  if (level) node.classList.add(level);
}

export function number(value, digits = 3) {
  const parsed = Number(value);
  return Number.isFinite(parsed) ? parsed.toFixed(digits) : '-';
}

// 숫자 입력 다이얼로그 (클릭 → 확인). const open = numberDialog(panelBody); const v = await open('제목', 지금값) — 취소면 null
export function numberDialog(parent) {
  const editDialog = document.createElement('dialog');
  editDialog.className = 'edit-dialog';
  const editForm = document.createElement('form');
  const editTitle = document.createElement('div');
  editTitle.className = 'edit-title';
  const editCurrent = document.createElement('div');
  editCurrent.className = 'edit-current';
  const editLabel = document.createElement('label');
  const editCaption = document.createElement('span');
  editCaption.textContent = '새 값';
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

  let editResolve = null;
  const finishEdit = (value) => {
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
  cancelEdit.textContent = '취소';
  cancelEdit.addEventListener('click', () => finishEdit(null));
  const applyEdit = document.createElement('button');
  applyEdit.type = 'button';
  applyEdit.className = 'primary';
  applyEdit.textContent = '확인';
  applyEdit.addEventListener('click', () => editForm.requestSubmit());
  editButtons.append(cancelEdit, applyEdit);

  return (caption, value) => new Promise((resolve) => {
    editResolve = resolve;
    editTitle.textContent = caption;
    editCurrent.textContent = `현재값: ${value}`;
    editCaption.textContent = '새 값';
    editInput.step = 'any';
    editInput.value = String(value);
    editDialog.showModal();
    editInput.focus();
    editInput.select();
  });
}
