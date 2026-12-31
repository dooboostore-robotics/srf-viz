#pragma once

#include "map/app_layer.hpp"

namespace srf_viz::qt::map {

// The robot from above, and a triangle that points where it looks. Without a model the triangle is filled
class RobotLayer final : public AppLayer {
 public:
  RobotLayer(VizModel& model, const drawing::Displays& displays) : AppLayer("model", model, displays) {}

 private:
  void draw(const MapBrush& brush, const std::string& app) override;
};

}  // namespace srf_viz::qt::map
