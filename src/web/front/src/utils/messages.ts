// 게이트웨이와 주고받는 바이트 ↔ 메시지 (C++ 의 net_protocol · wire 와 같은 차례, 작은 끝부터)
import { decodeMesh } from '../draw/mesh3d.ts';

const textDecoder = new TextDecoder();
const textEncoder = new TextEncoder();

export const KIND_NAMES: Record<number, string> = {
  1: 'Twist', 2: 'String', 3: 'TF', 4: 'Scan', 5: 'Imu', 6: 'Odom',
  7: 'JointState', 8: 'Grid', 9: 'Path', 10: 'Diagnostics', 11: 'Log',
  12: 'Pose', 13: 'PoseCov', 14: 'Empty', 15: 'Bool', 17: 'Image', 19: 'MapMarkers', 20: 'DiagnosticStatus', 21: 'PointCloud2', 22: 'NavSatFix', 23: 'CameraInfo', 24: 'Mesh', 27: 'Joy', 28: 'JoyFeedback', 29: 'BatteryState', 30: 'Audio',
};
export const RPC_MESSAGE = 6;  // rpc 의 답이 메시지 하나 (메시 전체 …) 인 프레임: 토픽 칸은 어느 토픽의 것인지 (받는 중 표시), 종류 뒤에 rpc 번호 (web_rpc.hpp)

export interface Point { x: number; y: number; z: number }
export interface Quaternion extends Point { w: number }
export interface Pose { position: Point; orientation: Quaternion }

export class Reader {
  view: DataView;
  offset: number;
  constructor(buffer: ArrayBuffer, offset = 0) {
    this.view = new DataView(buffer);
    this.offset = offset;
  }
  u8() { const value = this.view.getUint8(this.offset); this.offset += 1; return value; }
  u16() { const value = this.view.getUint16(this.offset, true); this.offset += 2; return value; }
  u32() { const value = this.view.getUint32(this.offset, true); this.offset += 4; return value; }
  f32() { const value = this.view.getFloat32(this.offset, true); this.offset += 4; return value; }
  f64() { const value = this.view.getFloat64(this.offset, true); this.offset += 8; return value; }
  bool() { return this.u8() !== 0; }
  str() {
    let length = this.u16();
    if (length === 0xffff) length = this.u32();  // 65535 바이트부터: 길이 u32 가 뒤따른다 (rpc_codec.hpp)
    return textDecoder.decode(this.bytes(length));
  }
  bytes(length: number) {
    const value = new Uint8Array(this.view.buffer as ArrayBuffer, this.view.byteOffset + this.offset, length);
    this.offset += length;
    return value;
  }
  doubles(count: number) { return this.list(count, () => this.f64()); }
  /** count 개를 차례로 읽는다. 없으면 앞에 적힌 개수 (u32) */
  list<T>(count: number, read: () => T): T[] {
    const items: T[] = [];
    for (let index = 0; index < count; ++index) items.push(read());
    return items;
  }
  remaining() { return this.view.byteLength - this.offset; }
}

export class Writer {
  private view = new DataView(new ArrayBuffer(256));  // 카메라 그림도 지나간다: 두 배씩 늘린다
  private length = 0;
  /** 다음 size 바이트의 자리 */
  private room(size: number) {
    const at = this.length;
    this.length += size;
    if (this.length > this.view.byteLength) {
      const grown = new Uint8Array(Math.max(this.length, 2 * this.view.byteLength));
      grown.set(new Uint8Array(this.view.buffer));
      this.view = new DataView(grown.buffer);
    }
    return at;
  }
  u8(value: number) { const at = this.room(1); this.view.setUint8(at, value); }
  u16(value: number) { const at = this.room(2); this.view.setUint16(at, value, true); }
  u32(value: number) { const at = this.room(4); this.view.setUint32(at, value, true); }
  f32(value: number) { const at = this.room(4); this.view.setFloat32(at, value, true); }
  f64(value: number) { const at = this.room(8); this.view.setFloat64(at, value, true); }
  str(value: string) {
    const bytes = textEncoder.encode(value);
    if (bytes.length < 0xffff) this.u16(bytes.length);
    else { this.u16(0xffff); this.u32(bytes.length); }
    this.bytes(bytes);
  }
  bytes(value: Iterable<number>) {
    const bytes = value instanceof Uint8Array ? value : Uint8Array.from(value), at = this.room(bytes.length);
    new Uint8Array(this.view.buffer).set(bytes, at);
  }
  result() { return new Uint8Array(this.view.buffer as ArrayBuffer, 0, this.length).slice(); }
}

export function twistBytes({ x, y, z }: Point, turn: number) {
  const writer = new Writer();
  for (const value of [x, y, z, 0, 0, turn]) writer.f64(value);
  return writer.result();
}
export function jointStateBytes(names: readonly string[], positions: readonly number[]) {
  const writer = new Writer();
  writer.f64(Date.now() / 1000);
  writer.str('');
  writer.u32(names.length);
  for (const name of names) writer.str(name);
  writer.u32(positions.length);
  for (const position of positions) writer.f64(position);
  writer.u32(0);  // velocities
  writer.u32(0);  // efforts
  return writer.result();
}
export function stringBytes(text: string) {
  const writer = new Writer();
  writer.str(text);
  return writer.result();
}

export function yawOf({ x, y, z, w }: Quaternion) {
  return Math.atan2(2 * (w * z + x * y), 1 - 2 * (y * y + z * z));
}

// 객체에 적은 차례대로 읽는다: 칸의 차례를 바꾸면 안 된다
const header = (r: Reader) => ({ stamp: r.f64(), frame: r.str() });
const point = (r: Reader): Point => ({ x: r.f64(), y: r.f64(), z: r.f64() });
const quaternion = (r: Reader): Quaternion => ({ x: r.f64(), y: r.f64(), z: r.f64(), w: r.f64() });
const pose = (r: Reader): Pose => ({ position: point(r), orientation: quaternion(r) });
const diagnosticStatus = (r: Reader) => ({
  level: r.u8(), name: r.str(), message: r.str(), hardware_id: r.str(),
  values: r.list(r.u32(), () => ({ key: r.str(), value: r.str() })),
});
const properties = (r: Reader) => {
  const all: Record<string, string> = {};
  for (let left = r.u32(); left > 0; --left) { const key = r.str(); all[key] = r.str(); }
  return all;
};

const DECODERS = {
  1: (r: Reader) => ({ linear: point(r), angular: point(r) }),
  2: (r: Reader) => ({ data: r.str() }),
  3: (r: Reader) => ({ transforms: r.list(r.u32(), () => ({ header: header(r), child: r.str(), translation: point(r), rotation: quaternion(r) })) }),
  4: (r: Reader) => {
    const scan = {
      header: header(r), angle_min: r.f64(), angle_max: r.f64(), angle_increment: r.f64(), range_min: r.f64(), range_max: r.f64(),
      ranges: r.list(r.u32(), () => r.f32()),
    };
    r.bytes(r.u32() * 4);  // intensities
    return scan;
  },
  5: (r: Reader) => {
    const top = header(r), orientation = quaternion(r);
    r.doubles(9);
    const angular = point(r);
    r.doubles(9);
    const linear = point(r);
    r.doubles(9);
    return { header: top, orientation, angular, linear };
  },
  6: (r: Reader) => {
    const top = header(r), child = r.str(), at = pose(r);
    r.doubles(36);
    const linear = point(r), angular = point(r);
    r.doubles(36);
    return { header: top, child, pose: at, linear, angular };
  },
  7: (r: Reader) => ({ header: header(r), names: r.list(r.u32(), () => r.str()), positions: r.doubles(r.u32()), velocities: r.doubles(r.u32()), efforts: r.doubles(r.u32()) }),
  8: (r: Reader) => ({ header: header(r), map_load_time: r.f64(), resolution: r.f64(), width: r.u32(), height: r.u32(), origin: pose(r), data: new Int8Array(r.bytes(r.u32())) }),
  9: (r: Reader) => ({ header: header(r), poses: r.list(r.u32(), () => ({ header: header(r), pose: pose(r) })) }),
  10: (r: Reader) => ({ header: header(r), status: r.list(r.u32(), () => diagnosticStatus(r)) }),
  11: (r: Reader) => ({ stamp: r.f64(), level: r.u8(), name: r.str(), message: r.str(), file: r.str(), function: r.str(), line: r.u32() }),
  12: (r: Reader) => ({ header: header(r), pose: pose(r) }),
  13: (r: Reader) => ({ header: header(r), pose: pose(r), covariance: r.doubles(36) }),
  14: () => ({}),
  15: (r: Reader) => ({ data: r.bool() }),
  17: (r: Reader) => ({ header: header(r), width: r.u32(), height: r.u32(), encoding: r.str(), step: r.u32(), data: r.bytes(r.u32()) }),
  19: (r: Reader) => ({  // srf_msgs/MapMarkers (map_marker): 마커(3D 자세) + 구역(polygon·box·sphere)
    header: header(r),
    markers: r.list(r.u32(), () => ({
      name: r.str(), kind: r.str(), frame_id: r.str(), owner: r.str(), pose: pose(r), scale: point(r), properties: properties(r), lifetime: r.f64(), persistent: r.bool(),
    })),
    zones: r.list(r.u32(), () => ({
      name: r.str(), kind: r.str(), frame_id: r.str(), owner: r.str(), shape: r.str(), polygon: r.list(r.u32(), () => ({ x: r.f64(), y: r.f64() })), min_z: r.f64(), max_z: r.f64(),
      pose: pose(r), size: point(r), properties: properties(r), lifetime: r.f64(), persistent: r.bool(),
    })),
  }),
  20: diagnosticStatus,  // diagnostic_msgs/DiagnosticStatus (diagnostics_toplevel_state)
  21: (r: Reader) => ({  // sensor_msgs/PointCloud2 — data 는 점 point_step 바이트씩 (fields 가 x·y·z·rgb 자리)
    header: header(r), height: r.u32(), width: r.u32(),
    fields: r.list(r.u32(), () => ({ name: r.str(), offset: r.u32(), datatype: r.u8(), count: r.u32() })),
    is_bigendian: r.bool(), point_step: r.u32(), row_step: r.u32(), data: r.bytes(r.u32()), is_dense: r.bool(),
  }),
  22: (r: Reader) => ({  // sensor_msgs/NavSatFix — altitude 가 NaN 이면 고도를 모른다
    header: header(r), status: { status: (r.u8() << 24) >> 24, service: r.u16() },  // status 는 int8 (NO_FIX -1)
    latitude: r.f64(), longitude: r.f64(), altitude: r.f64(), position_covariance: r.doubles(9), position_covariance_type: r.u8(),
  }),
  23: (r: Reader) => ({  // sensor_msgs/CameraInfo
    header: header(r), height: r.u32(), width: r.u32(), distortion_model: r.str(), d: r.doubles(r.u32()), k: r.doubles(9), r: r.doubles(9), p: r.doubles(12), binning_x: r.u32(), binning_y: r.u32(),
    roi: { x_offset: r.u32(), y_offset: r.u32(), height: r.u32(), width: r.u32(), do_rectify: r.bool() },
  }),
  24: (r: Reader) => decodeMesh(r),  // srf_msgs/Mesh
  27: (r: Reader) => ({ header: header(r), axes: r.list(r.u32(), () => r.f32()), buttons: r.list(r.u32(), () => r.u32() | 0) }),  // sensor_msgs/Joy
  28: (r: Reader) => ({ type: r.u8(), id: r.u8(), intensity: r.f32() }),  // sensor_msgs/JoyFeedback
  29: (r: Reader) => ({  // sensor_msgs/BatteryState — 재지 못한 값은 NaN
    header: header(r), voltage: r.f32(), temperature: r.f32(), current: r.f32(), charge: r.f32(), capacity: r.f32(), design_capacity: r.f32(), percentage: r.f32(),
    power_supply_status: r.u8(), power_supply_health: r.u8(), power_supply_technology: r.u8(), present: r.bool(),
    cell_voltage: r.list(r.u32(), () => r.f32()), cell_temperature: r.list(r.u32(), () => r.f32()), location: r.str(), serial_number: r.str(),
  }),
  30: (r: Reader) => ({ header: header(r), channels: r.u8(), sample_rate: r.u32(), sample_format: r.str(), data: r.bytes(r.u32()) }),  // srf_msgs/Audio
};
type Kind = keyof typeof DECODERS;
/** 종류 번호 → 메시지의 모양 */
export type Messages = { [K in Kind]: ReturnType<(typeof DECODERS)[K]> };

/** value 가 null = 모르는 종류 */
export function decodeFrame(buffer: ArrayBuffer) {
  const reader = new Reader(buffer);
  const type = reader.u8();
  const wireTopic = reader.str();
  const nul = wireTopic.indexOf('\0');  // "토픽\0이름#id" — 낸 App (게이트웨이가 원격에서 온 것에 붙인다). 이 App 안에서 낸 것은 이름만
  const topic = nul < 0 ? wireTopic : wireTopic.slice(0, nul);
  const origin = nul < 0 ? '' : wireTopic.slice(nul + 1);
  const kind = reader.u8();
  const id = type === RPC_MESSAGE ? reader.u32() : undefined;
  const value: Messages[Kind] | null = Object.hasOwn(DECODERS, kind) ? DECODERS[kind as Kind](reader) : null;
  return { type, topic, origin, kind, id, value };
}
