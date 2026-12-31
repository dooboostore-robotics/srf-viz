// <srf-viz-offline-note>: over the views while the robot is not connected: what was drawn is gone
import { Inject } from '@dooboostore/simple-boot';
import { elementDefine, onConnectedBefore, onConnectedBody } from '@dooboostore/simple-web-component';
import { TargetService } from '../services/TargetService.ts';
import { t } from '../utils/i18n.ts';

export default (w: Window) => {
  const tagName = 'srf-viz-offline-note';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class OfflineNote extends w.HTMLElement {
    @onConnectedBefore
    take(@Inject({ symbol: TargetService.SYMBOL }) targets: TargetService) {
      this.hidden = targets.isConnected();
      targets.connections.subscribe((connected) => { this.hidden = connected; });
    }

    @onConnectedBody
    render() {
      return `
        <div class="offline-card">
          <strong>${t('srf-viz.common.robot_not_connected')}</strong>
          <div>${t('srf-viz.common.the_last_data_was_cleared')}</div>
        </div>
      `;
    }
  }

  return tagName;
};
