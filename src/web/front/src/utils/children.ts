/** parent 의 자식을 names 와 차례까지 같게 한다. 있던 것은 다시 만들지 않는다: 포커스와 누름이 남는다 */
export function arrange<Child extends HTMLElement>(parent: HTMLElement, names: string[], nameOf: (child: Child) => string | undefined, make: (name: string) => Child): Child[] {
  const wanted = new Set(names), here = new Map(([...parent.children] as Child[]).map((child) => [nameOf(child) ?? '', child]));
  for (const [name, child] of here) if (!wanted.has(name)) child.remove();
  return names.map((name, i) => {
    const child = here.get(name) ?? make(name);
    if (parent.children[i] !== child) parent.insertBefore(child, parent.children[i] ?? null);
    return child;
  });
}
