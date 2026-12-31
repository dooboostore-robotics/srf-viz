#pragma once

#include <QColor>

#include "scene/app_layer.hpp"
#include "srf_engine/msgs.hpp"

namespace srf_viz::qt::scene {

// Where the wheels ("odom") and the filter ("filtered") say each App is: both of one App, then those of the next
class OdometryLayer final : public AppLayer {
 public:
  OdometryLayer(VizModel& model, const SceneDisplays& displays) : AppLayer("odom", model, displays) {}

 private:
  [[nodiscard]] bool draws() const override { return true; }  // each of the two has its own switch
  void draw(const SceneBrush& brush, const std::string& app) override;
  void draw_arrow(const SceneBrush& brush, const srf_engine::msgs::Odometry& odometry, const char* name, const QColor& color) const;
};

}  // namespace srf_viz::qt::scene
