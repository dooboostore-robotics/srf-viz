#pragma once

#include "drawing/displays.hpp"

namespace srf_viz::qt::scene {

// The displays of the 3D scene, and how big the points of clouds are
class SceneDisplays : public drawing::Displays {
 public:
  // off: the costmaps · collision · joint_axes until chosen, logs · status (the text over the picture) and frame_names because the web has none
  SceneDisplays() : Displays({"grid", "tf", "model", "scan", "imu", "odom", "filtered", "map", "plan", "local_plan", "trail", "axes"}) {}

  void set_point_scale(double scale) { point_scale_ = scale; }
  [[nodiscard]] double point_scale() const { return point_scale_; }  // 1 = as they are

 private:
  double point_scale_ = 1.0;
};

}  // namespace srf_viz::qt::scene
