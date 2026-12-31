// 종류마다 읽는 법. 메시지의 모양 (Messages) 은 여기서 나온다
import { decodeMesh } from '../draw/mesh3d.ts';
import { Reader } from './Reader.ts';

export const KIND_NAMES: Record<number, string> = {
  1: 'Twist', 2: 'String', 3: 'TF', 4: 'Scan', 5: 'Imu', 6: 'Odom',
  7: 'JointState', 8: 'Grid', 9: 'Path', 10: 'Diagnostics', 11: 'Log',
  12: 'Pose', 13: 'PoseCov', 14: 'Empty', 15: 'Bool', 17: 'Image', 19: 'MapMarkers', 20: 'DiagnosticStatus', 21: 'PointCloud2', 22: 'NavSatFix', 23: 'CameraInfo', 24: 'Mesh', 27: 'Joy', 28: 'JoyFeedback', 29: 'BatteryState', 30: 'Audio',
};
export const RPC_MESSAGE = 6;  // rpc 의 답이 메시지 하나 (메시 전체 …) 인 프레임: 토픽 칸은 어느 토픽의 것인지 (받는 중 표시), 종류 뒤에 rpc 번호 (web_rpc.hpp)

export interface Point { x: number; y: number; z: number }
export interface Quaternion extends Point { w: number }
export interface Pose { position: Point; orientation: Quaternion }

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
