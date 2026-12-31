#include "scene/layers/odometry_layer.hpp"

#include <QString>

#include "scene/scene_brush.hpp"
#include "scene/vectors.hpp"
#include "srf_engine/math.hpp"
#include "srf_viz/qt/viz_model.hpp"

namespace srf_viz::qt::scene {

void OdometryLayer::draw(const SceneBrush& brush, const std::string&) {
  if (const auto odom = model_.odom(); odom && displays_.draws("odom")) draw_arrow(brush, *odom, "odom", QColor(255, 95, 210, 230));
  if (const auto filtered = model_.filtered(); filtered && displays_.draws("filtered")) draw_arrow(brush, *filtered, "filtered", QColor(80, 220, 255, 230));
}

void OdometryLayer::draw_arrow(const SceneBrush& brush, const srf_engine::msgs::Odometry& odometry, const char* name, const QColor& color) const {
  const auto frame = frames_.frame(odometry.header.frame_id);
  if (!frame) return;
  const auto at = srf_engine::math::compose(*frame, transform_of(odometry.pose.pose));
  const QVector3D origin(static_cast<float>(at.translation.x), static_cast<float>(at.translation.y), 0.03F);
  brush.draw_yaw_arrow(origin, at.rotation, 0.35, color);
  brush.draw_label(origin + QVector3D(0.0F, 0.0F, 0.06F), name, color);
}

}  // namespace srf_viz::qt::scene
