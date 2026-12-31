// 보고 있는 화면 (2D · 3D) 에 그릴 App 과 따라갈 App. 무엇을 그릴지는 헤더의 대상이 정하고, 화면마다 끈 App 은 주소에 남는다 (hide.<화면 id> = 이름들)
import { Inject, Sim } from '@dooboostore/simple-boot';
import type { ConstructorType } from '@dooboostore/core';
import type { App } from '../models/App.ts';
import { AddressRepository } from '../repositories/AddressRepository.ts';
import type { Said } from '../utils/i18n.ts';
import { AppService } from './AppService.ts';
import { TargetService } from './TargetService.ts';
import { ViewService } from './ViewService.ts';

export namespace DrawnAppService {
  export const SYMBOL = Symbol.for('DrawnAppService');
  /** tone: 'base' | 'same' | 'other' */
  export interface Note { note: Said; tone: string }
}

export interface DrawnAppService {
  /** 대상 가운데 이 화면에서 끄지 않은 것. 기준 ★ 은 늘 (따라가기와 정보 줄이 그 App). [null] = App 이 없다: 꼬리표 없는 데이터 (로봇 한 대 직결) */
  all(): (App | null)[];
  /** 기준 ★, 없으면 그리는 첫 App */
  followed(): App | null;
  /** 이 화면에서 끈 App 의 이름들. 새로 붙은 App 은 켜진 채다 */
  hidden(): ReadonlySet<string>;
  /** 이 화면에서 끈 것은 이제 이것뿐 */
  hide(names: Iterable<string>): void;
  /** App (꼬리표) 이름 밑에 적을 것: 플러그인이 정한다 (srf-map: 이 로봇이 보는 지도) */
  noteOf?: (origin: string) => DrawnAppService.Note | null;
}

export default (container: symbol): ConstructorType<DrawnAppService> => {
  @Sim({ symbol: DrawnAppService.SYMBOL, container })
  class DrawnAppServiceImpl implements DrawnAppService {
    noteOf?: (origin: string) => DrawnAppService.Note | null;
    private readonly off = new Map<string, ReadonlySet<string>>();  // 그림마다 묻는다: 주소는 화면마다 한 번만 읽는다

    constructor(@Inject({ symbol: AppService.SYMBOL }) private readonly apps: AppService, @Inject({ symbol: TargetService.SYMBOL }) private readonly targets: TargetService,
      @Inject({ symbol: ViewService.SYMBOL }) private readonly views: ViewService, @Inject({ symbol: AddressRepository.SYMBOL }) private readonly address: AddressRepository) {}

    all() {
      if (!this.apps.size()) return [null];
      const hidden = this.hidden(), targets = new Set(this.targets.origins()), reference = this.targets.reference();
      return this.apps.all().filter(({ visible, origin, name }) => visible && (!targets.size || targets.has(origin)) && (!hidden.has(name) || origin === reference));
    }

    followed() {
      const reference = this.targets.reference();
      return reference ? this.apps.of(reference) : this.all()[0] ?? null;
    }

    hidden() {
      const key = this.key(), known = this.off.get(key) ?? new Set(this.address.values(key));
      this.off.set(key, known);
      return known;
    }

    hide(names: Iterable<string>) {
      const key = this.key(), off = new Set(names);
      this.off.set(key, off);
      this.address.keep({ [key]: [...off] });
    }

    private key() { return `hide.${this.views.active()?.id}`; }
  }
  return DrawnAppServiceImpl;
};
