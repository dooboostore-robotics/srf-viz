import { tr } from '../utils/i18n.ts';
import { urlState } from '../utils/url_state.ts';
import { element, select } from './util.ts';

// 화면에서 토픽 고르기 한 줄 (RViz Display 의 Topic 칸, Qt 는 qt/topic_picker.hpp — 같은 규칙):
//   const imu = topicPicker(panelBody, host, { label: 'imu', type: 'sensor_msgs/Imu', kind: 5, topic: 'imu/data', key: 'iphone.imu', qos: 'sensor',
//     onMessage(message, origin) { … },   // 고른 토픽의 메시지만 온다 — 바꾸면 부품이 다시 구독한다
//     onChange(topic) { … } });           // 다른 토픽으로 바꿨다 (앞의 값을 지울 때)
//   listening: false 면 구독하지 않고 시작한다 → imu.listen(true | false) 로 켜고 끈다 (크거나 만드는 데 드는 토픽을 볼 때만). qos 'latched' 면 이 화면만 켜고 끈다: 게이트웨이는 첫 화면이 켤 때 구독해 마지막 것을 들고 있다가, 듣는 화면에게만 한 번씩 준다. watch: true 면 줄이 안 보여도 available 을 고쳐 간다
//   await imu.ready() — 고른 토픽을 게이트웨이가 구독했다
//   imu.topic · imu.available (지금 내는 곳이 있나: true · false · null = 아직 모른다) · imu.choose('이름') ('' = 기본 이름으로)
// 목록 = 기준 ★ 로봇이 내는 같은 타입의 토픽 (없으면 붙은 App 모두), 직접 적기도 된다. 고른 것은 주소 (topic.<key>) 에 남고 기본 이름을 이긴다. 지금 내는 곳이 없으면 그렇다고 적는다.
const REFRESH_MS = 5000;
const kept = (key: string) => { const name = urlState.get('topic.' + key) ?? ''; return /^[\w~\/.-]{1,200}$/.test(name) ? name : ''; };

// App 의 자기 소개 (app/info) 에서 그 App 이 내는 type 의 토픽들 — C++ core/models/topics/topic_choice.cpp 와 같다
interface AppInfo { endpoints?: { publisher?: boolean; type: string; topic: string }[] }
export const topicsOfType = (info: AppInfo | null | undefined, type: string): string[] => [...new Set((info?.endpoints || []).filter((endpoint) => endpoint.publisher && endpoint.type === type).map((endpoint) => endpoint.topic))].sort();

// 화면의 host 가운데 여기서 쓰는 것
type OnMessage = (message: any, origin: string) => void;  // 메시지의 모양은 토픽마다 다르다
interface PickerHost {
  onTopic(name: string, callback: OnMessage, options: { allOrigins: boolean; onDemand: boolean }): () => void;
  registerTopic(topic: { name: string; kind?: number; qos?: string; source?: string; subscribe?: boolean; onDemand?: boolean }): Promise<unknown>;
  topicInfo(name: string): { subscribed?: boolean } | undefined;
  rpc(method: string, params: Record<string, unknown>): Promise<any>;
  toast(text: string): void;
  reference(): string | null | undefined;
  robots(): { origin: string }[];
}
interface PickerOptions {
  label: string;
  type: string;
  kind: number;
  topic: string;
  key: string;
  qos?: string;
  onMessage?: OnMessage;
  onChange?: (topic: string) => void;
  allOrigins?: boolean;
  listening?: boolean;
  watch?: boolean;
}

export function topicPicker(parent: ParentNode, host: PickerHost, { label, type, kind, topic: standard, key, qos = 'default', onMessage, onChange, allOrigins = false, listening = true, watch = false }: PickerOptions) {
  const line = element('div', 'field'), side = element('div'), note = element('div', 'value warn');
  side.style.cssText = 'display:grid;gap:2px;min-width:0';
  line.append(element('label', '', label), side);
  const list = select(side);
  list.style.minWidth = '0';
  list.setAttribute('aria-label', tr('Topic: %s', label));
  list.title = tr('Topics with the type %s, from the reference robot ★', type);
  side.append(note);
  parent.append(line);

  const picker = { topic: kept(key) || standard, available: null as boolean | null, element: line, choose, listen(on: boolean) { listening = on; listen(); }, ready: (): Promise<void> => turn };
  const onDemand = !listening && qos === 'latched';
  let found: string[] = [], stop: (() => void) | null = null, added = '';
  const show = () => {
    const names = [...new Set([...found, standard, picker.topic])].sort();  // 기본 이름 · 고른 이름은 지금 없어도 있다
    list.replaceChildren(...names.map((name) => new Option(name === standard ? tr('%s (default)', name) : name, name)), new Option(tr('Type a name…'), ''));
    list.value = picker.topic;
  };
  const tell = () => { note.textContent = tr('not there now'); note.hidden = picker.available !== false; };
  let turn: Promise<void> = Promise.resolve();  // 게이트웨이에 켜고 끄기는 차례로 (빨리 되돌아와도 끄기가 켜기를 앞지르지 않게)
  function listen() {
    stop?.();
    stop = null;
    if (!onMessage) return;
    const name = listening ? picker.topic : '';
    if (name) stop = host.onTopic(name, onMessage, { allOrigins, onDemand });
    if (onDemand && !name) return;
    turn = turn.then(async () => {
      if (onDemand) return void await host.registerTopic({ name, kind, qos, source: key, onDemand });
      if (added && added !== name) {  // 이 부품이 켠 것만 끈다 (다른 화면이 받던 것은 그대로). 다시 연결할 때 되살아나지 않게 등록도 꺼진 것으로 바꾼다
        await host.registerTopic({ name: added, kind, qos, source: key, subscribe: false });
        await host.rpc('topic/unsubscribe', { name: added });
        added = '';
      }
      if (!name) return;
      if (!host.topicInfo(name)?.subscribed) added = name;
      await host.registerTopic({ name, kind, qos, source: key });  // 이미 받는 중이면 그대로
    }).catch((error) => host.toast(`${label}: ${error.message}`));
  }
  function choose(next: string) {
    const name = next || standard;
    urlState.set('topic.' + key, name === standard ? null : name);  // 기본 이름이면 남기지 않는다 — App 이 기본을 바꾸면 따라간다
    const moved = name !== picker.topic;
    picker.topic = name;
    if (moved && picker.available !== null) picker.available = found.includes(name);
    show();
    tell();
    if (!moved) return;
    onChange?.(name);
    listen();
  }
  list.addEventListener('change', () => {
    const picked = list.value;
    list.value = picker.topic;
    const name = picked || window.prompt(tr('%s: topic name (%s)', label, type), picker.topic)?.trim();
    if (name) choose(name);
  });
  async function refresh() {
    const reference = host.reference(), apps = reference ? [reference] : host.robots().map((robot) => robot.origin);
    const answers = (await Promise.all(apps.map((app) => host.rpc('app/info', { app }).catch(() => null)))).filter((info) => Array.isArray(info?.endpoints));
    if (!answers.length || reference !== host.reference()) return;
    found = [...new Set(answers.flatMap((info) => topicsOfType(info, type)))];
    picker.available = found.includes(picker.topic) || (answers.length < apps.length ? null : false);  // 답하지 않은 App 이 있으면 "없다" 고 하지 않는다
    tell();
    if (document.activeElement !== list) show();  // 고르는 중에 목록을 바꾸지 않는다
  }
  window.addEventListener('robot-focus', () => { found = []; picker.available = null; show(); tell(); refresh(); });
  setInterval(() => { if (watch || line.offsetParent !== null) refresh(); }, REFRESH_MS);
  show();
  tell();
  listen();
  refresh();
  return picker;
}
