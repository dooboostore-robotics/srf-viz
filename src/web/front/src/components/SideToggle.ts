// <srf-viz-side-toggle data-side="left">: folds a side of the page, with its button or the key [ or ]. The address keeps it (left=0, right=0)
import { Inject } from '@dooboostore/simple-boot';
import { attribute, elementDefine, eventClickDelegateLight, eventKeydownWindow, onConnectedAfter, onConnectedBefore, onConnectedBody, query, subscribeSwcAppMessageBehaviorConnectedDone } from '@dooboostore/simple-web-component';
import { LANG_CHANGED } from '../VizAppBody.ts';
import { AddressRepository } from '../repositories/AddressRepository.ts';
import { tr } from '../utils/i18n.ts';
import { isShortcut } from '../utils/shortcut.ts';

const SIDES = {
  left: { sign: '◧', key: '[', title: 'srf-viz.app_header.fold_the_left_side' },
  right: { sign: '◨', key: ']', title: 'srf-viz.app_header.fold_the_right_side' },
};

export default (w: Window) => {
  const tagName = 'srf-viz-side-toggle';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class SideToggle extends w.HTMLElement {
    private address!: AddressRepository;
    private folded = false;
    @query('button') private button!: HTMLElement;

    @onConnectedBefore
    take(@Inject({ symbol: AddressRepository.SYMBOL }) address: AddressRepository) { this.address = address; }

    @onConnectedBody
    render() { return `<button id="toggle-${this.side()}" class="pane-toggle" type="button">${SIDES[this.side()].sign}</button>`; }

    @subscribeSwcAppMessageBehaviorConnectedDone(LANG_CHANGED)
    @attribute('button', 'title')
    @attribute('button', 'aria-label')
    renderLang() { return tr(SIDES[this.side()].title); }

    @onConnectedAfter
    start() { this.fold(this.address.values(this.side())[0] === '0'); }

    @eventClickDelegateLight('button')
    toggle() {
      this.fold(!this.folded);
      this.address.keep({ [this.side()]: this.folded ? ['0'] : [] });
    }

    @eventKeydownWindow
    onKey(event: KeyboardEvent) { if (isShortcut(event, SIDES[this.side()].key)) this.toggle(); }

    private side() { return this.dataset.side as keyof typeof SIDES; }

    private fold(folded: boolean) {
      this.folded = folded;
      w.document.body.classList.toggle(`hide-${this.side()}`, folded);
      this.button.classList.toggle('off', folded);
      this.button.ariaPressed = String(!folded);
    }
  }

  return tagName;
};
