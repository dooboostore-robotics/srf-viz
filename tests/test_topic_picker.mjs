// artifacts/web/src/plugin-parts/topic_picker.ts 시험 (node): 같은 타입을 내는 토픽만 고른다 (C++ 의 core::topics_of_type 과 같은 물음)
import assert from 'node:assert/strict';
import { topicsOfType } from '../artifacts/web/src/plugin-parts/topic_picker.ts';

const endpoints = [
  { topic: 'imu/data', type: 'sensor_msgs/Imu', publisher: true },
  { topic: 'phone/imu', type: 'sensor_msgs/Imu', publisher: true },
  { topic: 'phone/imu', type: 'sensor_msgs/Imu', publisher: true },
  { topic: 'other/imu', type: 'sensor_msgs/Imu', publisher: false },
  { topic: 'scan', type: 'sensor_msgs/LaserScan', publisher: true },
];
assert.deepEqual(topicsOfType({ endpoints }, 'sensor_msgs/Imu'), ['imu/data', 'phone/imu']);
assert.deepEqual(topicsOfType({ error: '답이 없다' }, 'sensor_msgs/Imu'), []);
assert.deepEqual(topicsOfType(null, 'sensor_msgs/Imu'), []);
