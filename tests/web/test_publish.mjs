// What the page sends for a command, byte for byte: driving, joints, a text, a pose, a service (the goals). Runs in a real Chrome on a real gateway:
// node test_publish.mjs <srf_viz_web> [folder of the page]. The bytes were taken from the page as it was before Writer changed; 65 before them: it moves the robot
import assert from 'node:assert/strict';
import { hasChrome, open, sleep } from './browser.mjs';
import { gateway } from './gateway.mjs';

if (!hasChrome()) { console.log('skipped: no Chrome'); process.exit(77); }
const SENT = {
  twist: '65021b00636d645f76656c5f74656c656f700070616b233100706132332332019a9999999999c93f9a9999999999b93f333333333333d33f00000000000000000000000000000000000000000000f8bf',
  stop: '021400636d645f76656c5f74656c656f700070616b233101000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000',
  joints: '6502170061726d2f6a6f696e745f636f6d6d616e640070616b23310700001040fc54d94100000200000006006a6f696e743107006772697070657202000000000000000000e03f7b14ae47e17a84bf0000000000000000',
  text: '0209007361790070616b2331020800eca791eab8b02041',
  pose: '020f00676f616c5f706f73650070616b23310c000000000000f83f03006d6170000000000000f43f00000000000000c0000000000000000000000000000000000000000000000000333333333333e33f9a9999999999e93f',
  goal: '{"id":0,"method":"navigate_to_pose","params":{"x":1.25,"y":-2,"yaw":0.5},"lang":"","sent":[]}',
};

const server = await gateway(process.argv[2], { www: process.argv[3] ?? new URL('../../artifacts/web', import.meta.url).pathname });
const page = await open(server.url + '?debug', { before: `{
  const send = WebSocket.prototype.send;
  WebSocket.prototype.send = function (data) { globalThis.sent = typeof data === 'string' ? data : Array.from(new Uint8Array(data.buffer ?? data), (byte) => byte.toString(16).padStart(2, '0')).join(''); return send.call(this, data); };
}` });
try {
  for (let i = 0; i < 100 && !await page.evaluate('Boolean(globalThis.srfViz?.host && globalThis.sent)'); ++i) await sleep(100);
  const sent = await page.evaluate(`(() => {
    const { host } = srfViz, now = Date.now, all = {};
    const one = (name, run) => { globalThis.sent = ''; run(); all[name] = sent; };
    Date.now = () => 1700000000250;
    one('twist', () => host.publishTwistToTargets('cmd_vel_teleop', 0.2, -1.5, 0.1, 0.3, ['pak#1', 'pa23#2']));
    one('stop', () => host.publishTwistToTargets('cmd_vel_teleop', 0, 0, 0, 0, ['pak#1']));
    one('joints', () => host.publishJointState('arm/joint_command\\0pak#1', ['joint1', 'gripper'], [0.5, -0.01]));
    one('text', () => host.publishString('say\\0pak#1', '집기 A'));
    one('pose', () => {
      const w = new host.Writer();
      w.f64(1.5); w.str('map');
      for (const value of [1.25, -2, 0, 0, 0, 0.6, 0.8]) w.f64(value);
      host.publish('goal_pose\\0pak#1', 12, w.result());
    });
    one('goal', () => { host.callService('navigate_to_pose', { x: 1.25, y: -2, yaw: 0.5 }).catch(() => {}); });
    Date.now = now;
    return all;
  })()`);
  sent.goal = sent.goal.replace(/"id":\d+/, '"id":0').replace(/"lang":"\w+"/, '"lang":""').replace(/"sent":\[\d+,\d+,\d+\]/, '"sent":[]');
  if (process.argv.includes('--print')) console.log(JSON.stringify(sent, null, 1));
  else assert.deepEqual(sent, SENT);
  console.log(`publish: ${Object.keys(sent).length} commands, the same bytes`);
} finally { await page.close(); await server.stop(); }
