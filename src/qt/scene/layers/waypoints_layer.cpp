#include "scene/layers/waypoints_layer.hpp"

#include <QPainter>
#include <QString>

#include "scene/scene_brush.hpp"
#include "srf_engine/math.hpp"

namespace srf_viz::qt::scene {

void WaypointsLayer::paint(const SceneBrush& brush, const Apps&) {
  const auto map = waypoints_.empty() ? std::nullopt : frames_.map();
  if (!map) return;
  const QColor color(255, 205, 70, 230);
  int number = 0;
  for (const auto& [x, y, yaw] : waypoints_) {
    const auto at = srf_engine::math::apply(*map, srf_engine::msgs::Vector3{x, y, 0.04});
    const QVector3D origin(static_cast<float>(at.x), static_cast<float>(at.y), 0.04F);
    brush.painter().setPen(color);
    brush.draw_dot(origin, 3.0, color);
    brush.draw_needle(origin, yaw + srf_engine::math::yaw_of(map->rotation), 0.20, color, 1.6);
    brush.draw_label(origin, QString("#%1").arg(++number), QColor(255, 235, 150));
  }
}

}  // namespace srf_viz::qt::scene
