// 메시 파일을 푸는 Worker: 큰 .dae 하나에 0.5 초쯤 걸린다. { url, buffer, scale } → { parts } 또는 { error }
import { meshParser } from './urdf_mesh.ts';

globalThis.onmessage = ({ data }: MessageEvent<{ url: string; buffer: ArrayBuffer; scale: number[] }>) => {
  try {
    globalThis.postMessage({ parts: meshParser(data.url)!(data.buffer, data.scale) });
  } catch (error) {
    globalThis.postMessage({ error: (error as Error).message });
  }
};
