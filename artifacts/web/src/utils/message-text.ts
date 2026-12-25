import type { Lang } from './lang.ts';

/** A message to read. limit = Infinity (to copy): nothing left out but the bytes of images and clouds */
export function messageText(value: unknown, lang: Lang, limit = 40000): string {
  const say = (en: string, ko: string) => (lang === 'ko' ? ko : en);  // one plain text, also for the clipboard: no pair of elements
  if (value === undefined) return say('(no message yet: they arrive while subscribed is on)', '(아직 받은 메시지가 없다. subscribed를 켜야 온다)');
  if (value === null) return say('(the browser cannot decode this type)', '(브라우저가 이 타입을 풀지 못한다)');
  const { data } = value as { data?: unknown };
  if (typeof data === 'string' && Object.keys(value).length === 1) {  // JSON inside a String topic: opened (diagnostics, states of nodes …)
    try { value = { data: JSON.parse(data) }; } catch { /* as it is */ }
  }
  const text = JSON.stringify(value, (_, v) => {
    if (ArrayBuffer.isView(v)) return `<${(v as Uint8Array).length} bytes>`;  // like to_json (json_bytes)
    if (limit !== Infinity && Array.isArray(v) && v.length > 32) return [...v.slice(0, 32), say(`… ${v.length.toLocaleString()} in total`, `… 모두 ${v.length.toLocaleString()}개`)];
    if (limit !== Infinity && typeof v === 'number' && !Number.isInteger(v)) return Number(v.toPrecision(6));
    return v;
  }, 2);
  return text.length > limit ? `${text.slice(0, limit)}\n… ${say(`(only the start of ${text.length.toLocaleString()} characters)`, `(모두 ${text.length.toLocaleString()}자, 여기는 앞부분만)`)}` : text;
}

/** navigator.clipboard is missing at http://<robot>: then through a hidden text area */
export async function copyText(text: string): Promise<boolean> {
  try {
    if (navigator.clipboard && window.isSecureContext) {
      await navigator.clipboard.writeText(text);
      return true;
    }
  } catch { /* the other way */ }
  const area = document.createElement('textarea');
  area.value = text;
  area.style.position = 'fixed';
  area.style.opacity = '0';
  document.body.append(area);
  area.select();
  const ok = document.execCommand('copy');
  area.remove();
  return ok;
}
