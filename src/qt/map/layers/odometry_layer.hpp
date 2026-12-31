#pragma once

#include "map/app_layer.hpp"
#include "srf_engine/msgs.hpp"

class QColor;

namespace srf_viz::qt::map {

// Where the wheels say that the robot is, and where the filter does
class OdometryLayer final : public AppLayer {
 public:
  OdometryLayer(VizModel& model, const drawing::Displays& displays) : AppLayer("odom", model, displays) {}

 private:
  void draw(const MapBrush& brush, const std::string& app) override;
  void draw_one(const MapBrush& brush, const srf_engine::msgs::Odometry& odometry, const QColor& color, const char* name) const;
};

}  // namespace srf_viz::qt::map
