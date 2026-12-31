#pragma once

#include "scene/app_layer.hpp"

namespace srf_viz::qt::scene {

// The points of the lidar, just above the floor
class ScanLayer final : public AppLayer {
 public:
  ScanLayer(VizModel& model, const SceneDisplays& displays) : AppLayer("scan", model, displays) {}

 private:
  void draw(const SceneBrush& brush, const std::string& app) override;
};

}  // namespace srf_viz::qt::scene
