#pragma once

#include "scene/app_layer.hpp"

namespace srf_viz::qt::scene {

// The axis that each joint of the URDF turns about or slides along, as in the web (srf-tf JointAxes.ts)
class JointAxesLayer final : public AppLayer {
 public:
  JointAxesLayer(VizModel& model, const SceneDisplays& displays) : AppLayer("joint_axes", model, displays) {}

 private:
  void draw(const SceneBrush& brush, const std::string& app) override;
};

}  // namespace srf_viz::qt::scene
