#include "map/layers/grid_layer.hpp"

#include <QPainter>

#include <cmath>

#include "drawing/displays.hpp"
#include "map/map_brush.hpp"
#include "map/map_camera.hpp"

namespace srf_viz::qt::map {

void GridLayer::paint(const MapBrush& brush, const Apps&) {
  if (!displays_.on("grid")) return;
  const auto& camera = brush.camera();
  auto& painter = brush.painter();
  painter.setPen(QPen(QColor(70, 80, 95, 85), 1.0));
  const double step = camera.scale() < 15.0 ? 5.0 : camera.scale() > 120.0 ? 0.5 : 1.0;
  const int width = camera.view().width(), height = camera.view().height();
  const QPointF from = camera.to_map(QPointF(0, height)), to = camera.to_map(QPointF(width, 0));
  for (double x = std::ceil(from.x() / step) * step; x <= to.x(); x += step) {
    const double at = camera.to_screen(x, 0).x();
    painter.drawLine(QPointF(at, 0), QPointF(at, height));
  }
  for (double y = std::ceil(from.y() / step) * step; y <= to.y(); y += step) {
    const double at = camera.to_screen(0, y).y();
    painter.drawLine(QPointF(0, at), QPointF(width, at));
  }
}

}  // namespace srf_viz::qt::map
