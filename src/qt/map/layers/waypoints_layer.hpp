#pragma once

#include <tuple>
#include <utility>
#include <vector>

#include "map/layer.hpp"

namespace srf_viz::qt::map {

// The goals to drive to one after the other, with their numbers
class WaypointsLayer final : public Layer {
 public:
  using Waypoints = std::vector<std::tuple<double, double, double>>;  // x, y, yaw on the map
  void set_waypoints(Waypoints waypoints) { waypoints_ = std::move(waypoints); }
  void paint(const MapBrush& brush, const Apps& apps) override;

 private:
  Waypoints waypoints_;
};

}  // namespace srf_viz::qt::map
