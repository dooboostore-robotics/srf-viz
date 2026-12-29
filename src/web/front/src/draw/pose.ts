// Points and poses (4 × 4, the first three rows count)
export type Point = readonly number[];
export type Matrix = readonly (readonly number[])[];

export const add = (a: Point, b: Point, by = 1) => a.map((value, i) => value + b[i] * by);
export const dot = (a: Point, b: Point) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
export const place = (pose: Matrix) => [pose[0][3], pose[1][3], pose[2][3]];
export const column = (pose: Matrix, i: number) => [pose[0][i], pose[1][i], pose[2][i]];
export const moved = (pose: Matrix, by: Point): Matrix => pose.map((row, i) => (i < 3 ? [row[0], row[1], row[2], row[3] + by[i]] : [...row]));

/** turned about one of its own axes, where it is */
export function turned(pose: Matrix, axis: number, angle: number): Matrix {
  const c = Math.cos(angle), s = Math.sin(angle), i = (axis + 1) % 3, j = (axis + 2) % 3;
  return pose.map((row) => {
    const next = [...row];
    [next[i], next[j]] = [row[i] * c + row[j] * s, row[j] * c - row[i] * s];
    return next;
  });
}
