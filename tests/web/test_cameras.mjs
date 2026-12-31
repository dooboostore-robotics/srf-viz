// Where a 2D view looks (src/web/front/src/models/MapCamera.ts). No page and no browser: node test_cameras.mjs
import assert from 'node:assert/strict';
import { MapCamera } from '../../src/web/front/src/models/MapCamera.ts';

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
console.log('cameras: 2D there and back, pan, zoom, fit, follow, address');
