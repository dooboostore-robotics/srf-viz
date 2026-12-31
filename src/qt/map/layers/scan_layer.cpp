#include "map/layers/scan_layer.hpp"

#include <QPainter>

#include <cmath>
#include <cstddef>
#include <vector>

#include "map/map_brush.hpp"
#include "map/map_camera.hpp"
#include "srf_engine/math.hpp"
#include "srf_viz/qt/viz_model.hpp"

namespace srf_viz::qt::map {

void ScanLayer::draw(const MapBrush& brush, const std::string&) {
  const auto scan = model_.scan();
  const auto sensor = scan ? frames_.frame(scan->header.frame_id) : std::nullopt;
  if (!sensor) return;
  const double yaw = srf_engine::math::yaw_of(sensor->rotation), c = std::cos(yaw), s = std::sin(yaw);
  std::vector<QPointF> points;
  points.reserve(scan->ranges.size());
  for (std::size_t i = 0; i < scan->ranges.size(); ++i) {
    const double range = static_cast<double>(scan->ranges[i]);
    if (!std::isfinite(range) || range < scan->range_min || range > scan->range_max) continue;
    const double angle = scan->angle_min + static_cast<double>(i) * scan->angle_increment;
    const double x = range * std::cos(angle), y = range * std::sin(angle);
    points.push_back(brush.camera().to_screen(sensor->translation.x + c * x - s * y, sensor->translation.y + s * x + c * y));
  }
  brush.painter().setPen(QPen(QColor(255, 80, 80, 210), 2.0));
  brush.painter().drawPoints(points.data(), static_cast<int>(points.size()));
}

}  // namespace srf_viz::qt::map
