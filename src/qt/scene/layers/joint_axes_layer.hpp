#pragma once

#include "scene/app_layer.hpp"

namespace srf_viz::qt::scene {

// The axes of the wheels and of the joints of the arm
class JointAxesLayer final : public AppLayer {
 public:
  JointAxesLayer(VizModel& model, const SceneDisplays& displays) : AppLayer("joint_axes", model, displays) {}

 private:
  void draw(const SceneBrush& brush, const std::string& app) override;
};

}  // namespace srf_viz::qt::scene
