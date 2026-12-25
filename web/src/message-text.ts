import { tr } from '../../www/i18n.js';

/** A message to read. limit = Infinity (to copy): nothing left out but the bytes of images and clouds */
export function messageText(value: unknown, limit = 40000): string {
  if (value === undefined) return tr('(no message yet: they arrive while subscribed is on)');
  if (value === null) return tr('(the browser cannot decode this type)');
  const { data } = value as { data?: unknown };
  if (typeof data === 'string' && Object.keys(value).length === 1) {  // JSON inside a String topic: opened (diagnostics, states of nodes …)
    try { value = { data: JSON.parse(data) }; } catch { /* as it is */ }
  }
  const text = JSON.stringify(value, (_, v) => {
    if (ArrayBuffer.isView(v)) return `<${(v as Uint8Array).length} bytes>`;  // like to_json (json_bytes)
    if (limit !== Infinity && Array.isArray(v) && v.length > 32) return [...v.slice(0, 32), tr('… %s in total', v.length.toLocaleString())];
    if (limit !== Infinity && typeof v === 'number' && !Number.isInteger(v)) return Number(v.toPrecision(6));
    return v;
  }, 2);
  return text.length > limit ? `${text.slice(0, limit)}\n… ${tr('(only the start of %s characters)', text.length.toLocaleString())}` : text;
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
