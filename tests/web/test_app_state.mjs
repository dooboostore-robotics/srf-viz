// What the page knows of each App: the last messages, tf, where the robot is, its shape. With messages made up here. Runs in a real Chrome: node test_app_state.mjs <srf_viz_web> [www]
import assert from 'node:assert/strict';
import { hasChrome, open, sleep } from './browser.mjs';
import { gateway } from './gateway.mjs';

if (!hasChrome()) { console.log('skipped: no Chrome'); process.exit(77); }
const URDF = `<robot name="r"><link name="base_link"><visual><geometry><box size="0.2 0.2 0.1"/></geometry></visual></link>
  <link name="link2"><visual><geometry><mesh filename="package://nowhere/arm.stl"/></geometry></visual><collision><geometry><cylinder radius="0.02" length="0.3"/></geometry></collision></link>
  <joint name="joint1" type="revolute"><parent link="base_link"/><child link="link2"/><origin xyz="0.1 0 0.2"/><axis xyz="0 0 1"/><limit lower="-1" upper="1"/></joint></robot>`;
const server = await gateway(process.argv[2], { www: process.argv[3] ?? new URL('../../artifacts/web', import.meta.url).pathname });
// no connection: what the server says of its robots (none) would clear what is made up here
const page = await open(server.url + '?lang=en&debug', { before: 'globalThis.WebSocket = class extends EventTarget { send() {} close() {} };' });
const { evaluate } = page;
const near = (value, expected, what) => value.forEach((item, i) => assert.ok(Math.abs(item - expected[i]) < 1e-6, `${what}: ${value} is not ${expected}`));
try {
  for (let i = 0; i < 80 && !await evaluate('Boolean(globalThis.srfViz)'); ++i) await sleep(100);
  await evaluate(`{
    const { host } = srfViz, gateway = document.querySelector('#app').simpleApplication.sim(Symbol.for('GatewayRepository'));
    const turn = (yaw) => ({ x: 0, y: 0, z: Math.sin(yaw / 2), w: Math.cos(yaw / 2) });
    globalThis.say = (origin, topic, kind, value) => gateway.frames.next({ type: 1, origin, topic, kind, value });
    globalThis.tf = (...links) => ({ transforms: links.map(([frame, child, x, y, z, yaw]) => ({ header: { frame }, child, translation: { x, y, z }, rotation: turn(yaw) })) });
    globalThis.notice = (message) => gateway.texts.next(message);
    globalThis.pose = () => { const at = host.robotPose(); return at && [at.x, at.y, at.yaw]; };
    globalThis.dot = () => document.querySelector('#app-dot').className;
    globalThis.host = host;
  } 0`);
  const ANT = 'ant#11aa', BEE = 'bee#22bb';
  const everything = `notice({ type: 'robot', connected: true });
    say('${ANT}', 'tf', 3, tf(['map', 'odom', 1, 2, 0, Math.PI / 2], ['odom', 'base_footprint', 0.5, 0, 0, 0.25], ['base_footprint', 'base_link', 0, 0, 0.1, 0]));
    say('${BEE}', 'odom', 6, { header: { frame: 'odom' }, pose: { position: { x: 7, y: 8, z: 0 }, orientation: { x: 0, y: 0, z: 0, w: 1 } } });
    say('${BEE}', 'tf', 3, tf(['odom', 'base_link', 3, 0, 0, 0]));
    say('${ANT}', 'robot_description', 2, { data: ${JSON.stringify(URDF)} });
    say('${ANT}', 'joint_states', 7, { names: ['joint1'], positions: [Math.PI / 2] });
    say('${ANT}', 'words', 2, { data: 'of ant' }); say('${BEE}', 'words', 2, { data: 'of bee' }); 0`;
  await evaluate(everything);

  // each App has its own
  await evaluate(`host.setReference('${ANT}'); 0`);
  near(await evaluate('pose()'), [1, 2.5, Math.PI / 2 + 0.25], 'map → odom → base_footprint');
  assert.deepEqual(await evaluate("[host.latest('words').data, host.tfFrames().sort(), host.lookup('map', 'nowhere')]"), ['of ant', ['base_footprint', 'base_link', 'map', 'odom'], null]);
  near(await evaluate("(({ r, t }) => [...t, r[0], r[3]])(host.frameTransform3d('base_link'))"), [1, 2.5, 0.1, Math.cos(Math.PI / 2 + 0.25), Math.sin(Math.PI / 2 + 0.25)], 'with the tilt');
  await evaluate(`host.setReference('${BEE}'); 0`);
  assert.deepEqual(await evaluate("[pose(), host.latest('words').data, host.urdfTransforms()]"), [[7, 8, 0], 'of bee', null]);
  // while it is drawn, the App that is drawn
  assert.deepEqual(await evaluate(`srfViz.drawing.withApp(srfViz.apps.get('${ANT}'), () => [host.latest('words').data, host.drawingApp().name])`), ['of ant', 'ant']);
  assert.equal(await evaluate('host.drawingApp()'), null);

  // no map yet: in odom. While it looks for its place that would be the wrong place
  assert.deepEqual(await evaluate("[host.frameTransform('base_link').x, host.frameTransform3d('base_link').t[0]]"), [3, 3]);
  await evaluate(`say('${BEE}', 'slam_status', 2, { data: 'localization' }); 0`);
  assert.deepEqual(await evaluate("[host.frameTransform('base_link'), host.frameTransform3d('base_link')]"), [null, null]);

  // the shape: joints as they are or as asked, the collision shape while there is no mesh, and a note about a mesh that is not there
  await evaluate(`host.setReference('${ANT}'); 0`);
  near(await evaluate("host.urdfTransforms().get('link2').slice(0, 2).flat()"), [0, -1, 0, 0.1, 1, 0, 0, 0], 'joint1 at 90 degrees');
  near(await evaluate("host.urdfTransforms(new Map()).get('link2').slice(0, 2).flat()"), [1, 0, 0, 0.1, 0, 1, 0, 0], 'joint1 at 0');
  assert.deepEqual(await evaluate('host.urdfVisuals().map(({ name }) => name)'), ['base_link', 'link2']);
  const note = "(({ hidden, title }) => [hidden, title])(document.querySelector('srf-viz-mesh-note > button'))";
  for (let i = 0; i < 50 && (await evaluate(note))[0]; ++i) await sleep(100);
  const [hidden, title] = await evaluate(note);
  assert.ok(!hidden && title.includes('package://nowhere/arm.stl'), 'the mesh that is not there: ' + title);
  page.troubles.splice(0);  // the browser says 404 too

  // a value that is old by now, a robot that goes, one that comes
  await evaluate(`notice({ type: 'changed', topic: 'words', origin: '${ANT}' }); 0`);
  assert.deepEqual(await evaluate("[host.latest('words') ?? null, dot()]"), [null, 'dot on']);
  assert.deepEqual(await evaluate("(notice({ type: 'robot', connected: false }), [pose(), host.tfFrames(), host.urdfTransforms(), dot(), host.reference()])"), [null, [], null, 'dot off', ANT]);
  await evaluate(everything);
  near(await evaluate('pose()'), [1, 2.5, Math.PI / 2 + 0.25], 'after it came back');
  assert.equal(await evaluate('dot()'), 'dot on');
  await sleep(1200);
  assert.ok(await evaluate(`(() => { const { hz, count } = srfViz.apps.everyone.stats.get('words'); return hz >= 0 && count === 2; })()`), 'both words are counted');
  assert.deepEqual(page.troubles.filter((line) => !line.includes('nowhere')), []);
} finally { await page.close(); await server.stop(); }
