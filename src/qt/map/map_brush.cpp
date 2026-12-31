#include "map/map_brush.hpp"

#include <QPainter>

#include <algorithm>
#include <cmath>

#include "map/map_camera.hpp"

namespace srf_viz::qt::map {

void MapBrush::draw_arrow(const QPointF& start, double yaw, double length, const QColor& color) const {
  const QPointF end(start.x() + std::cos(yaw) * length, start.y() - std::sin(yaw) * length);
  painter_.setPen(QPen(color, 2.0));
  painter_.drawLine(start, end);
  const double head = std::min(0.04 * camera_.scale(), 0.18 * length);
  for (const double side : {yaw + 2.6, yaw - 2.6}) painter_.drawLine(end, QPointF(end.x() + std::cos(side) * head, end.y() - std::sin(side) * head));
}

void MapBrush::draw_head(const QPointF& tip, double yaw, double size) const {
  for (const double side : {yaw - 0.5, yaw + 0.5}) painter_.drawLine(tip, QPointF(tip.x() - std::cos(side) * size, tip.y() + std::sin(side) * size));
}

}  // namespace srf_viz::qt::map
