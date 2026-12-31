#pragma once

#include <tuple>
#include <utility>
#include <vector>

#include "scene/scene_frames.hpp"
#include "scene/scene_layer.hpp"

namespace srf_viz::qt::scene {

// The goals to drive to one after the other, with their numbers
class WaypointsLayer final : public SceneLayer {
 public:
  using Waypoints = std::vector<std::tuple<double, double, double>>;  // x, y, yaw on the map
  explicit WaypointsLayer(const VizModel& model) : frames_(model) {}
  void set_waypoints(Waypoints waypoints) { waypoints_ = std::move(waypoints); }
  void paint(const SceneBrush& brush, const Apps& apps) override;

 private:
  const SceneFrames frames_;
  Waypoints waypoints_;
};

}  // namespace srf_viz::qt::scene
