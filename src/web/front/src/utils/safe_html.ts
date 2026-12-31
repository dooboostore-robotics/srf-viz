// HTML 글을 화면에 놓을 노드로 바꾼다. 실행되는 것은 뺀다: 서버의 Content-Security-Policy 도 막지만, 글 속에 남의 이름이 섞였을 때를 위해 넣기 전에 한 번 더
const NEVER = 'script, iframe, frame, object, embed, base, meta, link, animate, animateMotion, animateTransform, set';
const RUNS = /^(javascript:|vbscript:|data:(?!image\/))/i;

function clean(part: DocumentFragment) {
  for (const element of part.querySelectorAll('*')) {
    if (element.matches(NEVER)) { element.remove(); continue; }
    for (const { name, value } of [...element.attributes]) {
      if (/^on/i.test(name) || name === 'srcdoc' || RUNS.test(value.replace(/[\x00-\x20]/g, ''))) element.removeAttribute(name);
    }
    if ('content' in element && element.localName === 'template') clean((element as HTMLTemplateElement).content);
  }
}

/** template 안에서는 아무것도 돌거나 받아 오지 않는다. 다시 글로 만들지 않고 거른 노드를 그대로 준다 */
export const safeHtml = (document: Document, html: string) => {
  const { content } = Object.assign(document.createElement('template'), { innerHTML: html });
  clean(content);
  return content;
};
