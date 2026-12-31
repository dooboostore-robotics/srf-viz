// Where a 2D and a 3D view look (src/web/front/src/models/MapCamera.ts, OrbitCamera.ts), and who gets a press (Tools.ts). No page and no browser: node test_cameras.mjs
import assert from 'node:assert/strict';
import { MapCamera } from '../../src/web/front/src/models/MapCamera.ts';
import { OrbitCamera } from '../../src/web/front/src/models/OrbitCamera.ts';
import { Tools } from '../../src/web/front/src/models/Tools.ts';

const near = (value, expected) => { for (const key in expected) assert.ok(Math.abs(value[key] - expected[key]) < 1e-9, `${key}: ${value[key]} is not ${expected[key]}`); };
const camera = new MapCamera();
Object.assign(camera, { width: 800, height: 600 });
near(camera.toScreen(1, 1), { x: 460, y: 240 });  // y goes up
near(camera.toWorld(460, 240), { x: 1, y: 1 });

camera.pan(60, 60);  // the map comes along with the finger
near(camera.toWorld(460, 360), { x: 0, y: 0 });

const spot = { x: 100, y: 500 }, before = camera.toWorld(100, 500);
camera.zoom(2, spot);
near(camera.toWorld(100, 500), before);  // what is under the pointer stays there
near(camera, { scale: 120 });
camera.zoom(1e9, spot);
near(camera, { scale: 4000 });
near(camera.toWorld(100, 500), before);

camera.fit({ minX: -2, minY: 0, maxX: 8, maxY: 2 });
near(camera, { cx: 3, cy: 1, scale: 54 });
camera.fit({ minX: 1, minY: 1, maxX: 1, maxY: 1 });  // one point: as if it was 1 m
near(camera, { cx: 1, cy: 1, scale: 540 });
camera.follow({ x: 3, y: 1 });
near(camera, { cx: 1.3, cy: 1 });
camera.look(0, 7, 8);  // from an address that somebody wrote
near(camera, { cx: 7, cy: 8, scale: 5 });

const unseen = new MapCamera();
unseen.fit({ minX: 0, minY: 0, maxX: 4, maxY: 4 });  // never drawn, its size is not known
near(unseen, { cx: 2, cy: 2, scale: 60 });

// 3D
const eye = new OrbitCamera();
assert.equal(eye.project(0, 0, 0), null);  // never drawn
assert.equal(eye.pointer(400, 300).onPlane(0), null);
Object.assign(eye, { width: 800, height: 600 });
near(eye.project(0, 0, 0), { x: 400, y: 336, depth: 2.4 });
for (const [x, y, z] of [[0.7, -0.4, 0], [-1, 0.5, 0.3]]) {  // the pointer finds what is drawn there
  const at = eye.project(x, y, z), pointer = eye.pointer(at.x, at.y);
  near(pointer.onPlane(z), { x, y });
  near({ z: pointer.heightAt(x, y) }, { z });
}
eye.pitch = 1.25;
assert.equal(eye.pointer(400, 0).onPlane(0), null);  // above the horizon
eye.home();
const floor = eye.project(1, 0, 0);
eye.zoom(2);
assert.ok(eye.project(1, 0, 0).x < floor.x);
eye.zoom(1e9);
near(eye, { distance: 12 });
eye.home();
eye.pan(0, 100);  // the floor comes along with the finger
assert.ok(eye.project(0, 0, 0).y > 336);
eye.turn(10, 1000);
near(eye, { yaw: -0.63, pitch: 0.12 });

eye.home();
eye.raise(1);
for (let i = 0; i < 1000; ++i) eye.follow({ x: 2, y: 3 }, 4);  // a drone: what was raised by hand is on top of its height
near(eye, { tx: 2, ty: 3, tz: 5, raised: 1 });
eye.raise(99);
near(eye, { tz: 15 });
eye.look({ yaw: 1, pitch: 9, distance: 0, tx: 7, ty: 8, tz: 2 }, false);  // from an address, nobody was followed: the height is in it
near(eye, { pitch: 1.25, distance: 0.15, tz: 2, raised: 2 });
eye.follow({ x: 7, y: 8 }, 1.5);
near(eye, { tz: 2, raised: 0.5 });

const tools = new Tools(), takes = [], tool = (name, active = true) => ({ name, active: () => active, down: () => { takes.push(name); return name !== 'no'; } });
tools.add({ active() { throw new Error('a tool that is broken (this line is expected)'); } });
for (const one of [tool('off', false), tool('no'), tool('a'), tool('b')]) tools.add(one);
const press = () => tools.hold((one) => one.down())?.name;
assert.deepEqual([press(), press(), takes], ['a', undefined, ['no', 'a']]);  // one press at a time
tools.release();
assert.equal(press(), 'a');
console.log('cameras: 2D and 3D there and back, pan, zoom, turn, raise, fit, follow, address, one press for the tools');
