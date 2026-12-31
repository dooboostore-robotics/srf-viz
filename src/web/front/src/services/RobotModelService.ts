// 로봇의 모양 (robot_description = URDF) 을 관절값 (joint_states) 대로: 링크의 자리, 겉모습, 충돌 도형. 지금 그리는 App 의 것 (DrawingService)
import { Inject, Sim } from '@dooboostore/simple-boot';
import type { ConstructorType } from '@dooboostore/core';
import { mat4Apply, mat4Multiply, mat4Rpy, mat4Translate, type Matrix4 } from '../draw/mat4.ts';
import { shapeTriangles, type Triangles, visualColor } from '../draw/urdf_mesh.ts';
import type { Messages } from '../messages/index.ts';
import { type Shape, Urdf } from '../models/Urdf.ts';
import { MeshRepository } from '../repositories/MeshRepository.ts';
import { clamp } from '../utils/math.ts';
import { DrawingService } from './DrawingService.ts';

const KEPT = 8;  // 로봇마다 다른 URDF 를 번갈아 그린다

type Vector = [number, number, number];
interface Point { x: number; y: number; z: number }

export namespace RobotModelService {
  export const SYMBOL = Symbol.for('RobotModelService');
  /** 링크 → base_link 기준 4x4 변환 (행 우선) */
  export type Transforms = Map<string, Matrix4>;
  export type Filter = (link: string) => boolean;
  /** 삼각형으로 된 것. transform: base_link 기준 */
  export interface Visual { name: string; transform: Matrix4; triangles: Triangles; color?: number[] }
  export type Primitive = { name: string } & ({ type: 'box'; corners: number[][] } | { type: 'cylinder'; transform: Matrix4; radius: number; length: number } | { type: 'sphere'; center: number[]; radius: number });
}

export interface RobotModelService {
  /** 관절값을 주면 그 자세로, 아니면 지금 자세로. 로봇의 모양을 아직 모르면 null */
  transforms(positions?: ReadonlyMap<string, number> | null): RobotModelService.Transforms | null;
  linkFrames(): { name: string; point: number[] }[];
  /** 로봇의 겉모습: visual 마다 메시면 그 메시, 아니면 그 도형 — 모두 삼각형. 2D · 3D · MoveIt 이 이것을 그린다.
   *  메시를 아직 못 받았거나 못 읽었으면 그 링크의 충돌 도형 (충돌 메시는 못 읽었을 때만), 그것도 없으면 3 cm 상자. transforms 에 있는 링크만 */
  visuals(transforms?: RobotModelService.Transforms | null): RobotModelService.Visual[];
  /** 메시로 된 것만. 아직 못 받은 것은 빠진다 */
  meshItems(filter?: RobotModelService.Filter | null, useVisual?: boolean): RobotModelService.Visual[];
  primitives(filter?: RobotModelService.Filter | null, useVisual?: boolean): RobotModelService.Primitive[];
  boxes(filter?: RobotModelService.Filter | null): RobotModelService.Primitive[];
  /** joint1 … joint4 와 팔 끝의 자리 */
  armPoints(): Point[];
  /** 각 관절의 회전축 (base_link 기준) */
  jointAxes(): { name: string; point: Point; axis: Point }[];
  /** joint1 이 도는 자리: MoveIt 목표 yaw 와 닿는 공간의 면을 IK 와 같은 기준으로 맞춘다 */
  armOrigin(): Point;
  /** 이 pitch 로 닿는 팔 끝의 자리들 */
  workspace(pitch: number, q1?: number, steps?: number): number[][];
  /** 팔의 다른 자세 (moveit_arm: base → 팔 끝 사슬의 링크 자세들) 로 옮긴 링크 변환 — 지금 자세와 다른 링크만. 사슬에 매달린 링크 (그리퍼 · 손목 카메라) 도 따라간다 */
  posedLinks(path: Messages[9], tip?: string): RobotModelService.Transforms;
}

export default (container: symbol): ConstructorType<RobotModelService> => {
  @Sim({ symbol: RobotModelService.SYMBOL, container })
  class RobotModelServiceImpl implements RobotModelService {
    private readonly models = new Map<string, Urdf>();  // URDF 글 → 읽은 것

    constructor(@Inject({ symbol: DrawingService.SYMBOL }) private readonly drawing: DrawingService, @Inject({ symbol: MeshRepository.SYMBOL }) private readonly meshes: MeshRepository) {}

    transforms(positions: ReadonlyMap<string, number> | null = null) { return this.model()?.transforms(positions ?? this.positions()) ?? null; }

    linkFrames() {
      const transforms = this.transforms();
      if (!transforms) return [];
      const frames = [];
      for (const [name, transform] of transforms) {
        frames.push({ name, point: mat4Apply(transform, [0, 0, 0]) });
      }
      return frames;
    }

    visuals(transforms = this.transforms()) {
      const model = this.model();
      if (!model || !transforms) return [];
      const items: RobotModelService.Visual[] = [];
      for (const [name, linkTransform] of transforms) {
        const link = model.links.get(name);
        if (!link) continue;
        const add = (item: Shape, triangles: Triangles, color: number[] | undefined = item.color) => items.push({ name, transform: this.place(linkTransform, item), triangles, color });
        const addShape = (item: Exclude<Shape, { type: 'none' }>, color?: number[]) => add(item, item.triangles ??= shapeTriangles(item), color);
        let missing: Shape | null = null, broken = false;
        for (const item of link.visuals) {
          if (item.type === 'none') continue;
          if (item.type !== 'mesh') { addShape(item); continue; }
          const { parts, error } = this.meshes.mesh(item.filename, item.scale);
          // 파일이 정한 색이 먼저다. 새까만 것은 조금 띄운다: 0 에는 빛이 안 비쳐 모양이 안 보인다
          for (const { triangles, color } of parts) add(item, triangles, color ? visualColor(name, color).map((value) => Math.max(value, 40)) : item.color);
          if (!parts.length) missing = item, broken ||= error !== null;
        }
        if (!missing) continue;
        const drawn = items.length;
        for (const item of link.collisions) {
          if (item.type === 'none') continue;
          if (item.type !== 'mesh') { addShape(item, missing.color); continue; }
          if (broken) for (const { triangles } of this.meshes.mesh(item.filename, item.scale).parts) add(item, triangles, missing.color);
        }
        if (items.length === drawn) add(missing, shapeTriangles({ type: 'box', size: [0.03, 0.03, 0.03] }));
      }
      return items;
    }

    meshItems(filter?: RobotModelService.Filter | null, useVisual = true) {
      const model = this.model();
      const transforms = this.transforms();
      if (!model || !transforms) return [];
      const items: RobotModelService.Visual[] = [];
      for (const [name, link] of model.links) {
        if (filter && !filter(name)) continue;
        const linkTransform = transforms.get(name);
        if (!linkTransform) continue;
        const source = useVisual ? link.visuals : link.collisions;
        for (const item of source) {
          if (item.type !== 'mesh' || !item.filename) continue;
          const transform = this.place(linkTransform, item);
          for (const { triangles } of this.meshes.mesh(item.filename, item.scale).parts) items.push({ name, transform, triangles });
        }
      }
      return items;
    }

    primitives(filter?: RobotModelService.Filter | null, useVisual = false) {
      const model = this.model();
      const transforms = this.transforms();
      if (!model || !transforms) return [];
      const primitives: RobotModelService.Primitive[] = [];
      for (const [name, link] of model.links) {
        if (filter && !filter(name)) continue;
        const linkTransform = transforms.get(name);
        if (!linkTransform) continue;
        const visual = link.visuals.some((item) => item.type !== 'mesh' && item.type !== 'none');
        const source = useVisual && visual ? link.visuals : link.collisions;
        for (const item of source) {
          if (item.type === 'none' || item.type === 'mesh') continue;
          const transform = this.place(linkTransform, item);
          if (item.type === 'box') {
            const half = item.size.map((value) => Math.max(0.001, value * 0.5));
            const corners: number[][] = [];
            for (const sx of [-1, 1]) {
              for (const sy of [-1, 1]) {
                for (const sz of [-1, 1]) {
                  corners.push(mat4Apply(transform, [sx * half[0], sy * half[1], sz * half[2]]));
                }
              }
            }
            primitives.push({ name, type: 'box', corners });
          } else if (item.type === 'cylinder') {
            primitives.push({
              name, type: 'cylinder', transform,
              radius: Math.max(0.002, item.radius), length: Math.max(0.002, item.length),
            });
          } else if (item.type === 'sphere') {
            primitives.push({
              name, type: 'sphere', center: mat4Apply(transform, [0, 0, 0]),
              radius: Math.max(0.002, item.radius),
            });
          }
        }
      }
      return primitives;
    }
    boxes(filter?: RobotModelService.Filter | null) { return this.primitives(filter, false).filter((item) => item.type === 'box'); }

    armPoints() {
      const model = this.model();
      const transforms = this.transforms();
      if (!model || !transforms) return [];
      const points = [];
      for (const name of ['joint1', 'joint2', 'joint3', 'joint4']) {
        const joint = model.joint(name);
        const transform = joint && transforms.get(joint.child);
        if (transform) {
          points.push({ x: transform[0][3], y: transform[1][3], z: transform[2][3] });
        }
      }
      const tip = transforms.get('end_effector_link');
      if (tip) {
        points.push({ x: tip[0][3], y: tip[1][3], z: tip[2][3] });
      }
      return points;
    }

    jointAxes() {
      const model = this.model();
      const transforms = this.transforms();
      if (!model || !transforms) return [];
      const result = [];
      for (const name of ['joint1', 'joint2', 'joint3', 'joint4']) {
        const joint = model.joint(name);
        const transform = joint && transforms.get(joint.child);
        if (!joint || !transform) continue;
        const axis = joint.axis || [0, 0, 1];
        result.push({
          name,
          point: { x: transform[0][3], y: transform[1][3], z: transform[2][3] },
          axis: {
            x: transform[0][0] * axis[0] + transform[0][1] * axis[1] + transform[0][2] * axis[2],
            y: transform[1][0] * axis[0] + transform[1][1] * axis[1] + transform[1][2] * axis[2],
            z: transform[2][0] * axis[0] + transform[2][1] * axis[1] + transform[2][2] * axis[2],
          },
        });
      }
      return result;
    }

    armOrigin() {
      const fallback = { x: -0.08, y: 0.0, z: 0.108 };
      const model = this.model();
      if (!model) return fallback;
      const joint1 = model.joint('joint1');
      if (!joint1 || !joint1.child) return fallback;
      const transform = model.transforms(new Map()).get(joint1.child);
      if (!transform) return fallback;
      return { x: transform[0][3], y: transform[1][3], z: transform[2][3] };
    }

    workspace(pitch: number, q1 = 0, steps = 14) {
      const model = this.model();
      if (!model) return [];
      const limits = new Map<string, [number, number]>();
      for (const joint of model.joints) {
        if (!/^joint[1-4]$/.test(joint.name)) continue;
        const lower = Number.isFinite(joint.lower) ? joint.lower : -Math.PI;
        const upper = Number.isFinite(joint.upper) ? joint.upper : Math.PI;
        limits.set(joint.name, [Math.min(lower, upper), Math.max(lower, upper)]);
      }
      if (limits.size < 4) return [];
      const desired = clamp(Number(pitch) || 0, -1.5, 1.5);
      const q1Limits = limits.get('joint1')!;
      const q1Value = clamp(Number(q1) || 0, q1Limits[0], q1Limits[1]);
      const [q2a, q2b] = limits.get('joint2')!;
      const [q3a, q3b] = limits.get('joint3')!;
      const [q4a, q4b] = limits.get('joint4')!;
      const n = clamp(steps, 8, 20);
      const points: number[][] = [];
      const position = new Map([['joint1', q1Value]]);
      for (let i = 0; i <= n; ++i) {
        const q2 = q2a + (q2b - q2a) * i / n;
        for (let j = 0; j <= n; ++j) {
          const q3 = q3a + (q3b - q3a) * j / n;
          for (let k = 0; k <= n; ++k) {
            const q4 = q4a + (q4b - q4a) * k / n;
            position.set('joint2', q2);
            position.set('joint3', q3);
            position.set('joint4', q4);
            const tip = model.transforms(position).get('end_effector_link');
            if (!tip) continue;
            const axisZ = clamp(tip[2][0], -1, 1);
            const toolPitch = -Math.asin(axisZ);
            if (Math.abs(toolPitch - desired) > 0.05) continue;
            // pitch_down은 asin이라 뒤집힌 자세(도구가 뒤를 봄)도 같은 값이 된다.
            // 실제 목표는 도구 +x가 q1 반경 방향을 보는 해만 인정한다.
            const forward = tip[0][0] * Math.cos(q1Value) + tip[1][0] * Math.sin(q1Value);
            if (forward <= 0.05) continue;
            if (tip[2][3] < 0.02) continue;  // 바닥 아래/베이스에 박히는 점은 공간이 아니다
            points.push([tip[0][3], tip[1][3], tip[2][3]]);
          }
        }
      }
      return points;
    }

    posedLinks(path: Messages[9], tip = 'end_effector_link'): Map<string, Matrix4> {
      const model = this.model();
      const now = this.transforms();
      if (!model || !now) return new Map();
      const chain: string[] = [];
      for (let joint = model.jointOf(tip); joint; joint = model.jointOf(joint.parent)) {
        chain.unshift(joint.child);
        if (joint.parent === path.header.frame) break;
      }
      const posed = new Map<string, Matrix4>();
      if (chain.length !== path.poses.length) return posed;  // 다른 로봇 · 다른 사슬의 메시지
      path.poses.forEach(({ pose: { position: p, orientation: q } }, i) => posed.set(chain[i], [
        [1 - 2 * (q.y * q.y + q.z * q.z), 2 * (q.x * q.y - q.z * q.w), 2 * (q.x * q.z + q.y * q.w), p.x],
        [2 * (q.x * q.y + q.z * q.w), 1 - 2 * (q.x * q.x + q.z * q.z), 2 * (q.y * q.z - q.x * q.w), p.y],
        [2 * (q.x * q.z - q.y * q.w), 2 * (q.y * q.z + q.x * q.w), 1 - 2 * (q.x * q.x + q.y * q.y), p.z],
        [0, 0, 0, 1],
      ]));
      for (const [name, transform] of now) {  // 부모가 먼저 나온다
        if (posed.has(name)) continue;
        const joint = model.jointOf(name);
        if (!joint || !posed.has(joint.parent)) continue;
        const m = now.get(joint.parent)!;  // 부모 → 이 링크 (지금 관절값) 를 옮긴 부모에 붙인다
        const inverse = [0, 1, 2].map((r) => [m[0][r], m[1][r], m[2][r], -(m[0][r] * m[0][3] + m[1][r] * m[1][3] + m[2][r] * m[2][3])]);
        posed.set(name, mat4Multiply(posed.get(joint.parent)!, mat4Multiply([...inverse, [0, 0, 0, 1]], transform)));
      }
      for (const [name, transform] of posed) {
        if ([0, 1, 2].every((r) => [0, 1, 2, 3].every((c) => Math.abs(transform[r][c] - now.get(name)![r][c]) < 0.003))) posed.delete(name);
      }
      return posed;
    }

    private model(): Urdf | null {
      const text = this.drawing.state().last(2, 'robot_description')?.data;
      if (!text) return null;
      let model = this.models.get(text);
      if (!model) {
        if (this.models.size > KEPT) this.models.clear();
        this.models.set(text, (model = new Urdf(text)));
      }
      return model;
    }

    /** 지금 관절값 */
    private positions() {
      const { names = [], positions = [] } = this.drawing.state().last(7, 'joint_states') ?? {};
      return new Map(names.slice(0, positions.length).map((name, i) => [name, positions[i]]));
    }

    private place(linkTransform: Matrix4, { origin }: Shape) { return mat4Multiply(linkTransform, mat4Multiply(mat4Translate(...origin.xyz as Vector), mat4Rpy(...origin.rpy as Vector))); }
  }
  return RobotModelServiceImpl;
};
