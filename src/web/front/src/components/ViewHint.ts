// <srf-viz-view-hint>: what the mouse does in 2D or 3D, and after it what the plugins say (host.addHint). The view of a plugin explains itself in its own place
import { Inject } from '@dooboostore/simple-boot';
import { elementDefine, onConnectedAfter, onConnectedBefore } from '@dooboostore/simple-web-component';
import { ViewService } from '../services/ViewService.ts';
import { say, t } from '../utils/i18n.ts';

export default (w: Window) => {
  const tagName = 'srf-viz-view-hint';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class ViewHint extends w.HTMLElement {
    private views!: ViewService;

    @onConnectedBefore
    take(@Inject({ symbol: ViewService.SYMBOL }) views: ViewService) { this.views = views; }

    @onConnectedAfter
    start() {
      this.views.changes.subscribe(() => this.refresh());
      this.refresh();
    }

    private refresh() {
      const scene = this.views.active()?.scene;
      say(this, scene ? t((tr) => [tr(scene === '3d' ? 'srf-viz.viewer.left_drag_orbit_right_shift' : 'srf-viz.common.drag_pan_wheel_zoom_click'), ...this.views.hints().map((hint) => tr(hint))].join(' · ')) : '');
    }
  }

  return tagName;
};
