#include "scene/layers/joint_axes_layer.hpp"

#include "scene/scene_brush.hpp"

namespace srf_viz::qt::scene {

void JointAxesLayer::draw(const SceneBrush& brush, const std::string&) {
  for (const char* link : {"wheel_left_link", "wheel_right_link", "link2", "link3", "link4", "link5", "end_effector_link"})
    if (const auto frame = frames_.frame(link)) brush.draw_axes(*frame, 0.04, {QColor(255, 90, 90, 210), QColor(90, 235, 120, 210), QColor(110, 150, 255, 210)}, 1.4);
}

}  // namespace srf_viz::qt::scene
