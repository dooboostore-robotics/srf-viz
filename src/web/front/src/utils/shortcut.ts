// 글쇠 하나로 된 단축키
/** 글을 적는 칸 안인가: 글쇠는 그 칸의 것이다 */
export const isTyping = (target: EventTarget | null) => target instanceof HTMLInputElement || target instanceof HTMLSelectElement || target instanceof HTMLTextAreaElement;

/** 이 단축키를 눌렀나. 글을 적는 칸 안 · 누르고 있어 되풀이되는 것 · Ctrl 같은 것과 같이 누른 것은 아니다 */
export const isShortcut = ({ target, key, repeat, ctrlKey, metaKey, altKey }: KeyboardEvent, wanted: string) =>
  key.toLowerCase() === wanted && !repeat && !ctrlKey && !metaKey && !altKey && !isTyping(target);
