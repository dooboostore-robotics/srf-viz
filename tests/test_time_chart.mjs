// 웹의 시간 축 그래프 계산 (src/web/front/src/models/TimeChartModel.ts) 이 C++ (core/time_chart.hpp, tests/core/test_time_chart.cpp) 와 같은 답인지. node 로 돌린다
import assert from 'node:assert/strict';
import { TimeChartModel } from '../src/web/front/src/models/TimeChartModel.ts';

const chart = (cell, span = 10) => { const c = new TimeChartModel(); c.addCell({ title: 'a', unit: '', lines: [{ name: 'v' }], ...cell }); c.span = span; return c; };

{  // 화면 폭으로 줄여도 봉우리가 남는다
  const c = chart({});
  for (let i = 0; i <= 2000; ++i) c.push(0, 100 + i * 0.005, [i === 1234 ? 9 : i === 777 ? -9 : Math.sin(i * 0.1)], i * 0.005);
  const [view] = c.view(100, null, 10);
  assert.equal(view.strokes.length, 1);
  assert.ok(view.strokes[0].points.length <= 202);
  assert.equal(Math.max(...view.strokes[0].points.map((p) => p.y)), 9);
  assert.equal(Math.min(...view.strokes[0].points.map((p) => p.y)), -9);
}
{  // 빈틈 · 한 바퀴는 잇지 않는다
  const c = chart({ lines: [{ name: 'v' }, { name: 'w' }], wrap: 360 });
  const t = [0, 0.1, 2, 2.1, 2.2, 2.3];
  [1, 2, 3, 179, -179, -178].forEach((v, i) => c.push(0, t[i], [v, i === 4 ? NaN : 0], t[i]));
  const [view] = c.view(1000, null, 2.3);
  assert.deepEqual([0, 1].map((line) => view.strokes.filter((s) => s.line === line).length), [3, 3]);
}
{  // 멈춤 · 커서
  const c = chart({});
  for (let i = 0; i <= 100; ++i) c.push(0, 50 + i * 0.1, [i], i * 0.1);
  c.pause(true, 10);
  for (let i = 101; i <= 900; ++i) c.push(0, 50 + i * 0.1, [-1], i * 0.1);
  assert.equal(c.view(500, 0.5, 90)[0].values[0], 50);
  c.pause(false, 90);
  assert.equal(c.view(500, 0.5, 90)[0].values[0], -1);
}
{  // 끊기면 흘러가고, 시계가 뒤로 가면 새로 시작한다
  const c = chart({});
  for (let i = 0; i <= 10; ++i) c.push(0, 1000 + i * 0.1, [5], i * 0.1);
  assert.ok(Math.abs(c.view(500, null, 5)[0].strokes[0].points.at(-1).x - 0.6) < 1e-9);
  assert.ok(Number.isNaN(c.view(500, null, 5)[0].values[0]));
  c.push(0, 3, [7], 6);
  assert.equal(c.view(500, null, 6)[0].strokes[0].points.length, 1);
}
{  // 눈금 · 값이 온 뒤에만 보이는 칸
  const c = chart({ minRange: 2 });
  c.addCell({ title: 'hz', unit: 'Hz', lines: [{ name: 'v' }], minRange: 10, floor: 0, optional: true });
  c.push(0, 1, [9.81], 0);
  assert.equal(c.view(500, null, 0)[1].shown, false);
  c.push(1, 1, [99.8], 0);
  const [a, hz] = c.view(500, null, 0);
  assert.deepEqual([a.low, a.high, a.tickDigits], [9, 11, 1]);
  assert.deepEqual([hz.shown, hz.low, hz.high, hz.ticks.length], [true, 0, 150, 4]);
}
const axes = chart({ lines: [{ name: 'x' }, { name: 'y' }, { name: 'z', color: '#123456' }] });  // 색이 없는 선은 축의 색
assert.deepEqual(axes.cells[0].lines.map((line) => line.color), ['#ff5c5c', '#8be8b4', '#123456']);
console.log('time_chart ok');
