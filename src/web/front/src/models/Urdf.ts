// 로봇의 모양을 적은 글 (URDF, 토픽 robot_description) 을 읽은 것: 링크마다 겉모습 · 충돌 도형, 관절들
import { mat4Identity, mat4Multiply, mat4RotAxis, mat4Rpy, mat4Translate, type Matrix4 } from '../draw/mat4.ts';
import { rootLink, type Triangles, visualColor } from '../draw/urdf_mesh.ts';

interface Origin { xyz: number[]; rpy: number[] }
type Mesh = { type: 'mesh'; filename: string; scale: number[] };
type Geometry = { type: 'none' } | { type: 'box'; size: number[] } | { type: 'cylinder'; radius: number; length: number } | { type: 'sphere'; radius: number } | Mesh;
/** 링크의 겉모습 · 충돌 도형 하나. triangles: 도형을 한 번 삼각형으로 바꿔 둔 것 */
export type Shape = { origin: Origin; color: number[]; triangles?: Triangles } & Geometry;
interface Link { collisions: Shape[]; visuals: Shape[] }
interface Joint { name: string; type: string; parent: string; child: string; origin: Origin; axis: number[]; lower: number; upper: number; mimic: string | null; multiplier: number }

function vector(text: string | null | undefined, fallback: number[]) {
  if (!text) return fallback;
  const values = text.trim().split(/\s+/).map(Number);
  return values.length >= fallback.length && values.every(Number.isFinite) ? values : fallback;
}
function originOf(element: Element): Origin {
  const origin = element.getElementsByTagName('origin')[0];
  return {
    xyz: vector(origin?.getAttribute('xyz'), [0, 0, 0]),
    rpy: vector(origin?.getAttribute('rpy'), [0, 0, 0]),
  };
}
function geometryOf(element: Element): Geometry {
  const geometry = element.getElementsByTagName('geometry')[0];
  if (!geometry) return { type: 'none' };
  const box = geometry.getElementsByTagName('box')[0];
  if (box) {
    return { type: 'box', size: vector(box.getAttribute('size'), [0.01, 0.01, 0.01]) };
  }
  const cylinder = geometry.getElementsByTagName('cylinder')[0];
  if (cylinder) {
    return {
      type: 'cylinder',
      radius: Number(cylinder.getAttribute('radius') || 0.01),
      length: Number(cylinder.getAttribute('length') || 0.01),
    };
  }
  const sphere = geometry.getElementsByTagName('sphere')[0];
  if (sphere) {
    return { type: 'sphere', radius: Number(sphere.getAttribute('radius') || 0.01) };
  }
  const mesh = geometry.getElementsByTagName('mesh')[0];
  if (mesh) {
    return {
      type: 'mesh',
      filename: mesh.getAttribute('filename') || '',
      scale: vector(mesh.getAttribute('scale'), [1, 1, 1]),
    };
  }
  return { type: 'none' };
}

export class Urdf {
  readonly links = new Map<string, Link>();
  readonly joints: Joint[] = [];

  constructor(text: string) {
    const document = new DOMParser().parseFromString(text, 'text/xml');
    const clean = (value: string | null | undefined) => String(value || '').replace(/\$\{namespace\}/g, '');
    const materials = new Map<string, number[]>();
    for (const material of document.getElementsByTagName('material')) {  // 이름만 적힌 것은 다른 곳의 같은 이름을 가리킨다
      const rgba = material.getElementsByTagName('color')[0]?.getAttribute('rgba');
      if (rgba) materials.set(clean(material.getAttribute('name')), vector(rgba, [0.7, 0.7, 0.7]).slice(0, 3));
    }
    for (const link of document.getElementsByTagName('link')) {
      const name = clean(link.getAttribute('name'));
      const collect = (tag: string) => {
        const result: Shape[] = [];
        for (const item of link.getElementsByTagName(tag)) {
          const material = item.getElementsByTagName('material')[0];
          result.push({ origin: originOf(item), color: visualColor(name, materials.get(clean(material?.getAttribute('name')))), ...geometryOf(item) });
        }
        return result;
      };
      this.links.set(name, { collisions: collect('collision'), visuals: collect('visual') });
    }
    for (const joint of document.getElementsByTagName('joint')) {
      const parent = clean(joint.getElementsByTagName('parent')[0]?.getAttribute('link'));
      const child = clean(joint.getElementsByTagName('child')[0]?.getAttribute('link'));
      // ros2_control/<joint> 설정 블록에도 <joint name="joint1"> 가 있다.
      // parent/child 가 없는 것은 URDF 관절이 아니므로 버린다. (관절 한계 오염 방지)
      if (!parent || !child) continue;
      const mimicElement = joint.getElementsByTagName('mimic')[0];
      this.joints.push({
        name: clean(joint.getAttribute('name')),
        type: joint.getAttribute('type') || 'fixed',
        parent,
        child,
        origin: originOf(joint),
        axis: vector(joint.getElementsByTagName('axis')[0]?.getAttribute('xyz'), [0, 0, 1]),
        lower: Number(joint.getElementsByTagName('limit')[0]?.getAttribute('lower') ?? -Math.PI),
        upper: Number(joint.getElementsByTagName('limit')[0]?.getAttribute('upper') ?? Math.PI),
        mimic: mimicElement ? clean(mimicElement.getAttribute('joint')) : null,
        multiplier: Number(mimicElement?.getAttribute('multiplier') || 1),
      });
    }
  }

  static isArmLink(name: string) { return name === 'end_effector_link' || /^link[1-5]$/.test(name) || name.startsWith('gripper'); }

  joint(name: string) { return this.joints.find((joint) => joint.name === name); }
  /** 이 링크를 부모에 잇는 관절 */
  jointOf(child: string) { return this.joints.find((joint) => joint.child === child); }

  /** 관절값 (이름 → 값, 없는 관절은 0) 대로 놓은 링크들: 링크 → 뿌리 링크 기준 4x4 변환 */
  transforms(positions: ReadonlyMap<string, number>) {
    const byParent = new Map<string, Joint[]>();
    for (const joint of this.joints) {
      if (!joint.parent || !joint.child) continue;
      if (!byParent.has(joint.parent)) byParent.set(joint.parent, []);
      byParent.get(joint.parent)!.push(joint);
    }
    const transforms = new Map<string, Matrix4>();
    const visit = (link: string, transform: Matrix4, depth: number) => {
      if (depth > 64 || transforms.has(link)) return;
      transforms.set(link, transform);
      for (const joint of byParent.get(link) || []) {
        let position = positions.get(joint.name) ?? NaN;
        if (!Number.isFinite(position)) {
          position = joint.mimic ? (positions.get(joint.mimic) || 0) * joint.multiplier : 0;
        }
        let local = mat4Multiply(
            mat4Translate(joint.origin.xyz[0], joint.origin.xyz[1], joint.origin.xyz[2]),
            mat4Rpy(joint.origin.rpy[0], joint.origin.rpy[1], joint.origin.rpy[2]));
        if (joint.type === 'revolute' || joint.type === 'continuous') {
          local = mat4Multiply(local, mat4RotAxis(joint.axis, position));
        } else if (joint.type === 'prismatic') {
          local = mat4Multiply(local, mat4Translate(
              joint.axis[0] * position, joint.axis[1] * position, joint.axis[2] * position));
        }
        visit(joint.child, mat4Multiply(transform, local), depth + 1);
      }
    };
    visit(rootLink(this.links.keys(), this.joints), mat4Identity(), 0);
    return transforms;
  }
}
