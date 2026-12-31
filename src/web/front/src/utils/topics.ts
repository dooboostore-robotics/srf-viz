// 토픽 한 줄에 적는 글
import { KIND_NAMES } from '../messages/index.ts';
import type { TopicCatalogService } from '../services/TopicCatalogService.ts';

export const kindName = (kind: number) => KIND_NAMES[kind] ?? String(kind);
/** 이름 아래 작은 글: 센 것 · 종류 · 누가 쓰나 */
export const aboutTopic = ({ kind, source, stats_short }: TopicCatalogService.Info) => `${stats_short ? `${stats_short} · ` : ''}${kindName(kind)} · ${source || 'core'}`;
