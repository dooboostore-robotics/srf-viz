/** 패널의 제목 (h2) 을 누르면 접고 편다. 이미 한 패널은 그대로 둔다 */
export function makeCollapsible(section: HTMLElement | null) {
  if (!section || section.dataset.collapsible === '1') return;
  const heading = section.querySelector<HTMLElement>(':scope > h2');
  if (!heading) return;
  section.dataset.collapsible = '1';
  heading.setAttribute('role', 'button');
  heading.setAttribute('tabindex', '0');
  heading.setAttribute('aria-expanded', String(!section.classList.contains('collapsed')));

  const toggle = () => {
    const collapsed = !section.classList.contains('collapsed');
    section.classList.toggle('collapsed', collapsed);
    heading.setAttribute('aria-expanded', String(!collapsed));
  };
  heading.addEventListener('click', toggle);
  heading.addEventListener('keydown', (event) => {
    if (event.key === 'Enter' || event.key === ' ' || event.key === 'Spacebar') {
      event.preventDefault();
      toggle();
    }
  });
}
