// <srf-viz-scene-controls>: the line at the bottom right of the 3D view: how large the points are, and before it what the plugins put there (host.addSceneControl(element, '3d'))
import { Inject } from '@dooboostore/simple-boot';
import { elementDefine, eventChangeDelegateLight, eventInputDelegateLight, onConnectedBefore, onConnectedBody, query } from '@dooboostore/simple-web-component';
import { OrbitSceneService } from '../services/OrbitSceneService.ts';
import { ViewService } from '../services/ViewService.ts';
import { t } from '../utils/i18n.ts';

export default (w: Window) => {
  const tagName = 'srf-viz-scene-controls';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class SceneControls extends w.HTMLElement {
    private scene!: OrbitSceneService;
    @query('.point-size input') private slider!: HTMLInputElement;
    @query('.point-size .scale') private scale!: HTMLElement;

    @onConnectedBefore
    take(@Inject({ symbol: OrbitSceneService.SYMBOL }) scene: OrbitSceneService, @Inject({ symbol: ViewService.SYMBOL }) views: ViewService) {
      this.scene = scene;
      this.hidden = true;
      views.activated.subscribe((view) => { this.hidden = view?.scene !== '3d'; });
      views.controls.subscribe(({ element, scene: where }) => { if (where === '3d') this.prepend(element); });
    }

    @onConnectedBody
    render() {
      const { pointScale } = this.scene;
      return `<label class="point-size"><span>${t('srf-viz.viewer.point_size')}</span><input type="range" min="0.25" max="4" step="0.25" value="${pointScale}"><span class="scale">${pointScale}×</span></label>`;
    }

    @eventInputDelegateLight('.point-size input')
    onSize() {
      this.scene.pointScale = Number(this.slider.value);
      this.scale.textContent = `${this.slider.value}×`;
    }

    @eventChangeDelegateLight('.point-size input')
    onChosen() { this.scene.remember(); }
  }

  return tagName;
};
