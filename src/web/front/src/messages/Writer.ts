const textEncoder = new TextEncoder();

/** Reader 가 읽는 그대로 적는다 */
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
