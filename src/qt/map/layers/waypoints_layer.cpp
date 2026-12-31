#include "map/layers/waypoints_layer.hpp"

#include <QPainter>
#include <QString>

#include "map/map_brush.hpp"
#include "map/map_camera.hpp"

namespace srf_viz::qt::map {

void WaypointsLayer::paint(const MapBrush& brush, const Apps&) {
  auto& painter = brush.painter();
  int number = 0;
  for (const auto& [x, y, yaw] : waypoints_) {
    const QPointF point = brush.camera().to_screen(x, y);
    painter.setPen(QPen(QColor(255, 205, 60, 240), 2.0));
    painter.setBrush(QColor(255, 205, 60, 220));
    painter.drawEllipse(point, 4.0, 4.0);
    painter.setBrush(Qt::NoBrush);
    brush.draw_arrow(point, yaw, 0.20 * brush.camera().scale(), QColor(255, 205, 70, 230));
    painter.setPen(QColor(255, 235, 150));
    painter.drawText(point + QPointF(8.0, -8.0), QString("#%1").arg(++number));
  }
}

}  // namespace srf_viz::qt::map
