#pragma once

#include <optional>
#include <tuple>

#include "map/layer.hpp"

namespace srf_viz::qt::map {

// 보낸 주행 목표: 십자 + 도착 방향 화살표
class GoalLayer final : public Layer {
 public:
  using Goal = std::tuple<double, double, double>;  // x, y, yaw on the map
  void set_goal(std::optional<Goal> goal) { goal_ = goal; }
  void paint(const MapBrush& brush, const Apps& apps) override;

 private:
  std::optional<Goal> goal_;
};

}  // namespace srf_viz::qt::map
