#include "map/layers/goal_layer.hpp"

#include <QPainter>

#include "map/map_brush.hpp"
#include "map/map_camera.hpp"

namespace srf_viz::qt::map {

void GoalLayer::paint(const MapBrush& brush, const Apps&) {
  if (!goal_) return;
  const auto& [x, y, yaw] = *goal_;
  const QColor color(84, 209, 140);
  const QPointF point = brush.camera().to_screen(x, y);
  brush.painter().setPen(QPen(color, 2.0));
  brush.painter().drawLine(point - QPointF(7.0, 0.0), point + QPointF(7.0, 0.0));
  brush.painter().drawLine(point - QPointF(0.0, 7.0), point + QPointF(0.0, 7.0));
  brush.draw_arrow(point, yaw, 22.0, color);
}

}  // namespace srf_viz::qt::map
