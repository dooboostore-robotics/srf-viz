#pragma once

namespace srf_viz::qt {

// 주행 목표 표식 (map 좌표, 높이 · 방향 포함). draft = 3D 에서 놓기만 하고 아직 안 보낸 목표:
//   goal 도구로 누르고 끌기 = 로봇의 지금 높이에 놓기 + 방향, 표식 끌기 = 옮기기 (Shift 높이 · Ctrl 방향), Enter = goal_send_requested
struct GoalMarker {
  double x = 0.0, y = 0.0, z = 0.0, yaw = 0.0;
  bool draft = false;

  [[nodiscard]] double drawn_height() const { return z > 0.01 ? z : 0.5; }  // 높이 없는 목표는 0.5 m 에 보인다
};

}  // namespace srf_viz::qt
