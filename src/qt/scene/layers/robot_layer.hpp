#pragma once

#include "scene/app_layer.hpp"

namespace srf_viz::qt {
class PartPainter;
}

namespace srf_viz::qt::scene {

// The robot as its robot_description says (a box without one), with "collision" its collision shapes too, and which way it looks
class RobotLayer final : public AppLayer {
 public:
  RobotLayer(VizModel& model, const SceneDisplays& displays, PartPainter& parts) : AppLayer("model", model, displays), parts_(parts) {}

 private:
  void draw(const SceneBrush& brush, const std::string& app) override;

  PartPainter& parts_;
};

}  // namespace srf_viz::qt::scene
