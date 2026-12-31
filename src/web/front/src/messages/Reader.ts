const textDecoder = new TextDecoder();

/** 게이트웨이의 바이트를 차례로 읽는다 (C++ 의 net_protocol · wire 와 같은 차례, 작은 끝부터) */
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
