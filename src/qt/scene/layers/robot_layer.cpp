#include "scene/layers/robot_layer.hpp"

#include "part_painter.hpp"
#include "scene/scene_brush.hpp"
#include "scene/scene_camera.hpp"
#include "srf_viz/qt/robot_model.hpp"
#include "srf_viz/qt/viz_model.hpp"

namespace srf_viz::qt::scene {

void RobotLayer::draw(const SceneBrush& brush, const std::string&) {
  const auto& camera = brush.camera();
  const auto lookup = [this](const std::string& link) { return frames_.frame(link); };
  const auto parts = model_.robot_model().visuals(lookup);
  parts_.draw(brush.painter(), parts, camera.matrix(), camera.view(), 255);
  if (displays_.on("collision")) parts_.draw(brush.painter(), model_.robot_model().collisions(lookup), camera.matrix(), camera.view(), 70);
  const auto robot = frames_.robot();
  if (parts.empty() && robot) brush.draw_box(*robot, {0.3, 0.3, 0.12}, QColor(170, 178, 195, 150), QColor(220, 225, 235, 220));
  const auto footprint = frames_.frame("base_footprint");
  if (const auto& base = footprint ? footprint : robot)
    brush.draw_yaw_arrow(QVector3D(static_cast<float>(base->translation.x), static_cast<float>(base->translation.y), 0.02F), base->rotation, 0.42, QColor(80, 230, 255, 230));
}

}  // namespace srf_viz::qt::scene
