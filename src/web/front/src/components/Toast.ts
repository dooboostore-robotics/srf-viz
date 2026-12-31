// <srf-viz-toast>: one short message at the bottom right that goes away by itself
import { Inject } from '@dooboostore/simple-boot';
import { elementDefine, onConnectedBefore, onConnectedBody, query, updateClass } from '@dooboostore/simple-web-component';
import { NoticeService } from '../services/NoticeService.ts';
import { say } from '../utils/i18n.ts';

export default (w: Window) => {
  const tagName = 'srf-viz-toast';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class Toast extends w.HTMLElement {
    private timer = 0;
    @query('.toast') private box!: HTMLElement;

    @onConnectedBefore
    take(@Inject({ symbol: NoticeService.SYMBOL }) notices: NoticeService) { notices.notices.subscribe((notice) => this.show(notice)); }

    @onConnectedBody
    render() {
      return '<div class="toast"></div>';
    }

    /** the next message takes the place of this one */
    @updateClass('.toast')
    private show({ text, ms, ok }: NoticeService.Notice) {
      w.clearTimeout(this.timer);
      this.timer = w.setTimeout(() => this.hide(), ms);
      say(this.box, text);
      return { ok, show: true };
    }

    @updateClass('.toast')
    private hide() { return { show: false }; }
  }

  return tagName;
};
