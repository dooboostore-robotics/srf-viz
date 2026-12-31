#pragma once

#include <QString>

#include <array>
#include <optional>
#include <utility>
#include <vector>

#include "srf_engine/msgs.hpp"
#include "srf_viz/qt/tip_handle.hpp"

namespace srf_viz::qt {

// MoveIt-lite 미리보기. 좌표는 모두 base_link 기준이며, 그릴 때 fixed_frame으로 변환한다.
struct ArmPreview {
  bool active = false;
  std::vector<srf_engine::msgs::Transform> links;  // link1..link5 (URDF 체인 순서)
  srf_engine::msgs::Vector3 tcp{};
  std::vector<srf_engine::msgs::Vector3> tcp_path;
  std::optional<srf_engine::msgs::Transform> target;  // 목표 TCP 프레임
  QString target_label;
  std::optional<TipHandle::Grip> grip;                   // 목표의 그리퍼 벌림
  std::array<bool, 3> turns{true, true, true};           // 이 팔이 손끝을 돌릴 수 있는 축
  std::vector<std::pair<srf_engine::msgs::Transform, std::array<double, 3>>> touch_boxes;  // 손이 닿아도 되는 물체: 자리 · 온 길이 (반투명)
};

}  // namespace srf_viz::qt
