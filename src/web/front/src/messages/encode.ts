// 화면이 보내는 메시지의 바이트
import type { Point } from './decode.ts';
import { Writer } from './Writer.ts';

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
