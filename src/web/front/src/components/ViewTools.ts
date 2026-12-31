// <srf-viz-view-tools>: the line under the tabs. A group of buttons for every kind of view ('scene': 2D and 3D), only the one of the shown view is seen.
// Fit, follow and the grid are always in the group 'scene', an overlay with a tool adds its switch there, a view with its own tools has a group with its id
import { Inject } from '@dooboostore/simple-boot';
import { attribute, createElement, elementDefine, eventChangeDelegateLight, eventClickDelegateLight, eventKeydownWindow, onConnectedAfter, onConnectedBefore, onConnectedBody, query, subscribeSwcAppMessageBehaviorConnectedDone } from '@dooboostore/simple-web-component';
import { LANG_CHANGED } from '../VizAppBody.ts';
import type { View } from '../models/View.ts';
import { DisplayService } from '../services/DisplayService.ts';
import { FollowService } from '../services/FollowService.ts';
import { MapSceneService } from '../services/MapSceneService.ts';
import { OverlayService } from '../services/OverlayService.ts';
import { ViewService } from '../services/ViewService.ts';
import { say, t, tr, type Said } from '../utils/i18n.ts';
import { isShortcut } from '../utils/shortcut.ts';

export default (w: Window) => {
  const tagName = 'srf-viz-view-tools';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class ViewTools extends w.HTMLElement {
    private views!: ViewService;
    private overlays!: OverlayService;
    private displays!: DisplayService;
    private follow!: FollowService;
    private scene!: MapSceneService;
    @query('#follow') private box!: HTMLInputElement;

    @onConnectedBefore
    take(@Inject({ symbol: ViewService.SYMBOL }) views: ViewService, @Inject({ symbol: OverlayService.SYMBOL }) overlays: OverlayService, @Inject({ symbol: DisplayService.SYMBOL }) displays: DisplayService,
      @Inject({ symbol: FollowService.SYMBOL }) follow: FollowService, @Inject({ symbol: MapSceneService.SYMBOL }) scene: MapSceneService) {
      this.views = views;
      this.overlays = overlays;
      this.displays = displays;
      this.follow = follow;
      this.scene = scene;
      views.changes.subscribe(() => this.fill());
      views.activated.subscribe((view) => this.show(view));
      overlays.changes.subscribe(() => this.fill());
      displays.changes.subscribe(() => this.sync());
      follow.changes.subscribe(() => this.sync());
    }

    @onConnectedBody
    render() {
      return `
        <div class="view-tool-group" data-group="scene" hidden>
          <button id="fit" class="view-tool" type="button">${t('srf-viz.common.fit')}</button>
          <label class="view-tool view-follow"><input id="follow" type="checkbox"> ${t('srf-viz.common.follow_f')}</label>
          <button class="view-tool" type="button" data-setting="grid">${t('srf-viz.common.grid')}</button>
        </div>
      `;
    }

    @subscribeSwcAppMessageBehaviorConnectedDone(LANG_CHANGED)
    @attribute('#fit', 'title', { valueKey: 'fit' })
    @attribute('.view-follow', 'title', { valueKey: 'follow' })
    renderLang() {
      return { fit: tr('srf-viz.view_tools.fit_all_into_the_view'), follow: tr('srf-viz.view_tools.follow_the_reference_robot_f') };
    }

    @eventClickDelegateLight('#fit')
    onFit() {
      this.scene.fit();
      this.scene.remember();
    }

    @eventClickDelegateLight('[data-setting]')
    onSwitch(event: Event) {
      const key = (event.target as HTMLElement).closest<HTMLElement>('[data-setting]')!.dataset.setting!;
      this.displays.set(key, !this.displays.isOn(key));
    }

    @eventChangeDelegateLight('#follow')
    onFollow() { this.follow.set(this.box.checked); }

    @eventKeydownWindow
    onKey(event: KeyboardEvent) { if (isShortcut(event, 'f')) this.follow.set(!this.follow.on()); }

    /** a button for each one that has none yet */
    private fill() {
      for (const { key, tool } of this.overlays.all()) if (key && tool) this.add('scene', key, tool);
      for (const { id, tools } of this.views.all()) if (Array.isArray(tools)) for (const { key, label } of tools) this.add(id, key, label);
      this.sync();
    }

    private add(name: string, key: string, label: Said) {
      const group = this.groups().find((one) => one.dataset.group === name) ?? this.appendChild(createElement<HTMLElement>(w, 'div', { attrs: { class: 'view-tool-group', 'data-group': name }, property: { hidden: true } }));
      if ([...group.children].some((one) => (one as HTMLElement).dataset.setting === key)) return;
      group.append(say(createElement<HTMLButtonElement>(w, 'button', { attrs: { type: 'button', class: 'view-tool', 'data-setting': key } }), label));
    }

    /** no line at all for a view without buttons */
    private show(view: View | null) {
      const name = view?.tools === true ? 'scene' : view?.id;
      for (const group of this.groups()) group.hidden = group.dataset.group !== name;
      this.classList.toggle('has-tools', this.groups().some((group) => !group.hidden));
    }

    @onConnectedAfter
    sync() {
      this.box.checked = this.follow.on();
      for (const button of this.querySelectorAll<HTMLElement>('[data-setting]')) button.classList.toggle('active', this.displays.isOn(button.dataset.setting!));
    }

    private groups() { return [...this.children] as HTMLElement[]; }
  }

  return tagName;
};
