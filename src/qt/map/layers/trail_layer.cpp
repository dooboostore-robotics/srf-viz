#include "map/layers/trail_layer.hpp"

#include <QPainter>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

#include "map/map_brush.hpp"
#include "map/map_camera.hpp"

namespace srf_viz::qt::map {

void TrailLayer::keep_only(const Apps& apps) {
  std::erase_if(trails_, [&](const auto& trail) { return std::ranges::find(apps, trail.first) == apps.end(); });
}

void TrailLayer::draw(const MapBrush& brush, const std::string& app) {
  const auto body = frames_.frame("base_footprint");
  if (!body) return;
  auto& trail = trails_[app];
  const Point here{body->translation.x, body->translation.y};
  if (trail.empty() || std::hypot(here.x - trail.back().x, here.y - trail.back().y) > 0.05) {
    if (trail.size() == 4000) trail.pop_front();
    trail.push_back(here);
  }
  if (trail.size() > 1 && displays_.draws(key_)) draw_trail(brush, trail);
}

void TrailLayer::draw_trail(const MapBrush& brush, const Trail& trail) {
  std::vector<QPointF> points;
  points.reserve(trail.size());
  for (const auto& [x, y] : trail) points.push_back(brush.camera().to_screen(x, y));
  auto& painter = brush.painter();
  painter.setPen(QPen(QColor(140, 185, 255, 190), 1.6));
  painter.drawPolyline(points.data(), static_cast<int>(points.size()));
  const QColor color(140, 185, 255, 210);
  double gone = 0.0;
  for (std::size_t i = 1; i + 1 < trail.size(); ++i) {
    const double dx = trail[i].x - trail[i - 1].x, dy = trail[i].y - trail[i - 1].y;
    gone += std::hypot(dx, dy);
    if (gone < 1.0) continue;
    gone = 0.0;
    painter.setBrush(color);
    painter.drawEllipse(points[i], 2.0, 2.0);
    painter.setBrush(Qt::NoBrush);
    brush.draw_arrow(points[i], std::atan2(dy, dx), 0.12 * brush.camera().scale(), color);
  }
}

}  // namespace srf_viz::qt::map
