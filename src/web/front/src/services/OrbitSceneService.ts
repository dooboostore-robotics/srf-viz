// 3D 화면: 어디서 보나 (주소의 cam3), 점의 크기 (dots), 그 위를 누르고 끄는 도구. 그리고 누르는 것은 components/OrbitScene.ts
import { Inject, Sim } from '@dooboostore/simple-boot';
import type { ConstructorType } from '@dooboostore/core';
import type { Painter3d } from '../draw/Painter3d.ts';
import { OrbitCamera } from '../models/OrbitCamera.ts';
import { Tools } from '../models/Tools.ts';
import { AddressRepository } from '../repositories/AddressRepository.ts';
import { clamp, round } from '../utils/math.ts';
import { FollowService } from './FollowService.ts';

const HOME = '-0.55,0.62,2.4,0';

export namespace OrbitSceneService {
  export const SYMBOL = Symbol.for('OrbitSceneService');
}

export interface OrbitSceneService {
  readonly camera: OrbitCamera;
  /** 그리고 있는 화면의 붓: 표시의 draw3d 안에서 쓴다 */
  painter: Painter3d | null;
  /** 점 크기 배수. shortcut: WebGL 이 없을 때의 CPU 그리기는 안 따른다 */
  pointScale: number;
  readonly tools: Tools<SrfViz.Tool3d>;
  /** 보는 자리와 점의 크기를 주소에 남긴다. 따라가는 동안에는 보는 점을 적지 않는다: 로봇이 정한다 */
  remember(): void;
}

export default (container: symbol): ConstructorType<OrbitSceneService> => {
  @Sim({ symbol: OrbitSceneService.SYMBOL, container })
  class OrbitSceneServiceImpl implements OrbitSceneService {
    readonly camera = new OrbitCamera();
    readonly tools = new Tools<SrfViz.Tool3d>();
    painter: Painter3d | null = null;
    pointScale: number;

    constructor(@Inject({ symbol: AddressRepository.SYMBOL }) private readonly address: AddressRepository, @Inject({ symbol: FollowService.SYMBOL }) private readonly following: FollowService) {
      const [yaw, pitch, distance, tz, tx = 0, ty = 0] = address.numbers('cam3');
      if (tz !== undefined) this.camera.look({ yaw, pitch, distance, tx, ty, tz }, following.on());
      this.pointScale = clamp(address.numbers('dots')[0] ?? 1, 0.25, 4);
      following.changes.subscribe(() => this.remember());
    }

    remember() {
      const { camera, pointScale } = this, { yaw, pitch, distance, tx, ty, tz } = camera, follow = this.following.on(), middle = follow ? [] : [tx, ty].map(round);
      const seen = [...[yaw, pitch, distance, follow ? camera.raised : tz].map(round), ...(middle.some(Boolean) ? middle : [])].join(',');
      this.address.keep({ cam3: seen === HOME ? [] : [seen], dots: pointScale === 1 ? [] : [String(pointScale)] });
    }
  }
  return OrbitSceneServiceImpl;
};
