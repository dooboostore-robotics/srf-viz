#pragma once

#include "scene/app_layer.hpp"

namespace srf_viz::qt::scene {

// Which way the IMU says it looks
class ImuLayer final : public AppLayer {
 public:
  ImuLayer(VizModel& model, const SceneDisplays& displays) : AppLayer("imu", model, displays) {}

 private:
  void draw(const SceneBrush& brush, const std::string& app) override;
};

}  // namespace srf_viz::qt::scene
