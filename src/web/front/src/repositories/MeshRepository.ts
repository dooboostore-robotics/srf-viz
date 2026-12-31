// 로봇 모양의 메시 파일 (package://<패키지>/<경로>, STL · COLLADA): 파일마다 한 번만 받아 모든 화면이 같이 쓴다
import { Sim } from '@dooboostore/simple-boot';
import { Subject, type ConstructorType, type Observable } from '@dooboostore/core';
import { meshParser, type MeshPart } from '../draw/urdf_mesh.ts';
import { t, type Said } from '../utils/i18n.ts';

export namespace MeshRepository {
  export const SYMBOL = Symbol.for('MeshRepository');
  /** parts: 아직 못 받았으면 비어 있다. error: 못 읽은 까닭 */
  export interface Mesh { filename: string; parts: MeshPart[]; error: Said | null }
}

export interface MeshRepository {
  /** 처음 부르면 받기 시작한다 */
  mesh(filename: string, scale: number[]): MeshRepository.Mesh;
  /** 못 읽은 것들 */
  failures(): MeshRepository.Mesh[];
  /** 못 읽은 것을 잊는다: 다음에 부를 때 다시 받는다 */
  forgetFailures(): void;
  /** 하나를 다 읽었거나 못 읽었다 */
  readonly finished: Observable<void>;
}

export default (container: symbol): ConstructorType<MeshRepository> => {
  @Sim({ symbol: MeshRepository.SYMBOL, container })
  class MeshRepositoryImpl implements MeshRepository {
    private readonly meshes = new Map<string, MeshRepository.Mesh>();
    private reader: Worker | null = null;
    private reading: Promise<unknown> = Promise.resolve();
    readonly finished = new Subject<void>();

    mesh(filename: string, scale: number[]) {
      const key = `${filename}|${scale.join(',')}`;
      let mesh = this.meshes.get(key);
      if (!mesh) {
        const fresh: MeshRepository.Mesh = mesh = { filename, parts: [], error: null };
        this.meshes.set(key, fresh);
        this.load(fresh, scale).catch((error: Error) => { fresh.error = error.message; }).then(() => this.finished.next());
      }
      return mesh;
    }
    failures() { return [...this.meshes.values()].filter(({ error }) => error); }
    forgetFailures() { for (const [key, { error }] of this.meshes) if (error) this.meshes.delete(key); }

    private async load(mesh: MeshRepository.Mesh, scale: number[]) {
      const url = this.address(mesh.filename);
      if (!url) mesh.error = t('srf-viz.urdf.not_package_package_path');
      else if (!meshParser(url)) mesh.error = 'not STL or COLLADA';
      else {
        const response = await fetch(url);
        if (response.ok) mesh.parts = await this.read(url, await response.arrayBuffer(), scale);
        else mesh.error = t('srf-viz.urdf.check_that_the_package_is', response.status);
      }
    }

    /** package://<패키지>/<경로> → /package/<패키지>/<경로>: 서버가 viz App 의 packages 표 (app.yaml) 로 푼다 */
    private address(filename: string) {
      const match = /^package:\/\/([^/]+)\/(.+)$/.exec(filename);
      return match ? `/package/${match[1]}/${match[2]}` : '';
    }

    /** 파일 하나를 Worker 가 푼다, 온 차례대로 하나씩 */
    private read(url: string, buffer: ArrayBuffer, scale: number[]): Promise<MeshPart[]> {
      const turn = this.reading.catch(() => {}).then(() => new Promise<MeshPart[]>((resolve, reject) => {
        const reader = this.reader ??= new Worker(new URL('./mesh_read.js', import.meta.url), { type: 'module' });
        reader.onmessage = ({ data }: MessageEvent<{ parts?: MeshPart[]; error?: string }>) => (data.parts ? resolve(data.parts) : reject(new Error(data.error)));
        reader.onerror = (event) => { this.reader = null; reject(new Error(event.message || 'mesh_read.js')); };
        reader.postMessage({ url, buffer, scale }, [buffer]);
      }));
      this.reading = turn;
      return turn;
    }
  }
  return MeshRepositoryImpl;
};
