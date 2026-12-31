import { safeHtml } from '../utils/safe_html.ts';

/** 플러그인이 내놓은 화면 하나 (가운데 탭 또는 오른쪽 칸): 처음 보일 때 만들고, 보일 때와 떠날 때 알린다 */
export class PluginScreen {
  private element: HTMLElement | null = null;
  private shown = false;

  constructor(private readonly host: SrfViz.Host, private readonly definition: SrfViz.PluginScreen, private readonly room: HTMLElement) {}

  show(on: boolean) {
    if (on === this.shown) return;
    this.shown = on;
    try {
      if (on) {
        this.element ??= this.make();
        this.definition.connected?.(this.host, this.element);
      } else if (this.element) this.definition.disconnected?.(this.host, this.element);
    } catch (error) {  // 이 화면만 비고 나머지는 그대로
      console.error(error);
      this.host.toast((error as Error).message);
    }
  }

  private make(): HTMLElement {
    const { factory } = this.definition, made = typeof factory === 'function' ? factory(this.host) : factory;
    const { document } = this.host.window, element = typeof made === 'string' ? document.createElement('div') : made;
    if (typeof made === 'string') element.append(safeHtml(document, made));
    this.room.append(element);
    return element;
  }
}
