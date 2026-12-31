// <srf-viz-mesh-note>: one line on the view when meshes of the robot could not be read. A press reads them again
import { Inject } from '@dooboostore/simple-boot';
import { elementDefine, eventClickDelegateLight, onConnectedAfter, onConnectedBefore, onConnectedBody, query } from '@dooboostore/simple-web-component';
import { MeshRepository } from '../repositories/MeshRepository.ts';
import { say, t, type Tr } from '../utils/i18n.ts';

export default (w: Window) => {
  const tagName = 'srf-viz-mesh-note';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class MeshNoteImpl extends w.HTMLElement {
    private meshes!: MeshRepository;
    @query('button') private note!: HTMLButtonElement;

    @onConnectedBefore
    take(@Inject({ symbol: MeshRepository.SYMBOL }) meshes: MeshRepository) { this.meshes = meshes; }

    @onConnectedBody
    render() { return '<button type="button" hidden></button>'; }

    @onConnectedAfter
    listen() { this.meshes.finished.subscribe(() => this.show()); }

    @eventClickDelegateLight('button')
    again() {
      this.meshes.forgetFailures();
      this.show();
    }

    private show() {
      const failed = this.meshes.failures();
      this.note.hidden = !failed.length;
      if (!failed.length) return;
      const lines = (tr: Tr) => failed.map(({ filename, error }) => `${filename}: ${tr(error!)}`);
      say(this.note, t((tr) => tr('srf-viz.urdf.robot_meshes_not_loaded_drawn', failed.length, lines(tr)[0])));
      say(this.note, t((tr) => lines(tr).join('\n')), 'title');
    }
  }

  return tagName;
};
