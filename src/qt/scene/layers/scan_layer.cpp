#include "scene/layers/scan_layer.hpp"

#include <QPainter>
#include <QPolygonF>

#include <cmath>
#include <cstddef>

#include "scene/scene_brush.hpp"
#include "scene/scene_camera.hpp"
#include "srf_engine/math.hpp"
#include "srf_viz/qt/viz_model.hpp"

namespace srf_viz::qt::scene {

void ScanLayer::draw(const SceneBrush& brush, const std::string&) {
  const auto scan = model_.scan();
  const auto frame = scan ? frames_.frame(scan->header.frame_id) : std::nullopt;
  if (!frame) return;
  QPolygonF points;
  for (std::size_t i = 0; i < scan->ranges.size(); ++i) {
    const double range = static_cast<double>(scan->ranges[i]);
    if (!std::isfinite(range)) continue;
    const double angle = scan->angle_min + static_cast<double>(i) * scan->angle_increment;
    const auto hit = srf_engine::math::apply(*frame, srf_engine::msgs::Vector3{range * std::cos(angle), range * std::sin(angle), 0.0});
    if (const auto at = brush.camera().project(QVector3D(static_cast<float>(hit.x), static_cast<float>(hit.y), 0.04F))) points << *at;
  }
  brush.painter().setPen(QPen(QColor(255, 85, 85, 230), 2.0));
  brush.painter().drawPoints(points);
}

}  // namespace srf_viz::qt::scene
