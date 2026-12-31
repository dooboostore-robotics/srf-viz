// 4×4 변환 행렬 (행 우선): 부모 ← 자식
export type Matrix4 = number[][];

export function mat4Identity(): Matrix4 {
  return [[1, 0, 0, 0], [0, 1, 0, 0], [0, 0, 1, 0], [0, 0, 0, 1]];
}
export function mat4Multiply(a: Matrix4, b: Matrix4): Matrix4 {
  const out = [[0, 0, 0, 0], [0, 0, 0, 0], [0, 0, 0, 0], [0, 0, 0, 0]];
  for (let row = 0; row < 4; ++row) {
    for (let column = 0; column < 4; ++column) {
      for (let k = 0; k < 4; ++k) out[row][column] += a[row][k] * b[k][column];
    }
  }
  return out;
}
export function mat4Translate(x: number, y: number, z: number): Matrix4 {
  return [[1, 0, 0, x], [0, 1, 0, y], [0, 0, 1, z], [0, 0, 0, 1]];
}
export function mat4RotX(angle: number): Matrix4 {
  const c = Math.cos(angle);
  const s = Math.sin(angle);
  return [[1, 0, 0, 0], [0, c, -s, 0], [0, s, c, 0], [0, 0, 0, 1]];
}
export function mat4RotY(angle: number): Matrix4 {
  const c = Math.cos(angle);
  const s = Math.sin(angle);
  return [[c, 0, s, 0], [0, 1, 0, 0], [-s, 0, c, 0], [0, 0, 0, 1]];
}
export function mat4RotZ(angle: number): Matrix4 {
  const c = Math.cos(angle);
  const s = Math.sin(angle);
  return [[c, -s, 0, 0], [s, c, 0, 0], [0, 0, 1, 0], [0, 0, 0, 1]];
}
export function mat4Rpy(roll: number, pitch: number, yaw: number): Matrix4 {
  return mat4Multiply(mat4Multiply(mat4RotZ(yaw), mat4RotY(pitch)), mat4RotX(roll));
}
export function mat4RotAxis(axis: readonly number[], angle: number): Matrix4 {
  const length = Math.hypot(axis[0], axis[1], axis[2]) || 1;
  const x = axis[0] / length;
  const y = axis[1] / length;
  const z = axis[2] / length;
  const c = Math.cos(angle);
  const s = Math.sin(angle);
  const t = 1 - c;
  return [
    [t * x * x + c, t * x * y - s * z, t * x * z + s * y, 0],
    [t * x * y + s * z, t * y * y + c, t * y * z - s * x, 0],
    [t * x * z - s * y, t * y * z + s * x, t * z * z + c, 0],
    [0, 0, 0, 1],
  ];
}
export function mat4Apply(matrix: readonly (readonly number[])[], point: readonly number[]) {
  return [
    matrix[0][0] * point[0] + matrix[0][1] * point[1] + matrix[0][2] * point[2] + matrix[0][3],
    matrix[1][0] * point[0] + matrix[1][1] * point[1] + matrix[1][2] * point[2] + matrix[1][3],
    matrix[2][0] * point[0] + matrix[2][1] * point[1] + matrix[2][2] * point[2] + matrix[2][3],
  ];
}
