#include "map/layers/path_layer.hpp"

#include <QPainter>

#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

#include "map/map_brush.hpp"
#include "map/map_camera.hpp"
#include "srf_engine/math.hpp"
#include "srf_viz/qt/viz_model.hpp"

namespace srf_viz::qt::map {

PathLayer::PathLayer(std::string key, Path path, const QColor& color, VizModel& model, const drawing::Displays& displays) : AppLayer(std::move(key), model, displays), path_(path), color_(color) {}

void PathLayer::draw(const MapBrush& brush, const std::string&) {
  const auto path = (model_.*path_)();
  if (!path || path->poses.empty()) return;
  std::optional<srf_engine::msgs::Transform> frame;  // none = it is on the map already
  if (!path->header.frame_id.empty() && path->header.frame_id != "map") {
    frame = frames_.frame(path->header.frame_id);
    if (!frame) return;
  }
  struct Point {
    double x, y, yaw;
  };
  std::vector<Point> way;
  std::vector<QPointF> points;
  const double turned = frame ? srf_engine::math::yaw_of(frame->rotation) : 0.0;
  for (const auto& pose : path->poses) {
    srf_engine::msgs::Vector3 at{pose.pose.position.x, pose.pose.position.y, 0.0};
    if (frame) at = srf_engine::math::apply(*frame, at);
    way.push_back({at.x, at.y, srf_engine::math::yaw_of(pose.pose.orientation) + turned});
    points.push_back(brush.camera().to_screen(at.x, at.y));
  }
  auto& painter = brush.painter();
  painter.setPen(QPen(color_, 1.5));
  painter.setBrush(Qt::NoBrush);
  painter.drawPolyline(points.data(), static_cast<int>(points.size()));
  const QColor arrow(color_.red(), color_.green(), color_.blue(), 210);
  double gone = 1e9;  // the first one gets an arrow too
  for (std::size_t i = 0; i < way.size(); ++i) {
    const bool last = i + 1 == way.size();
    if (i > 0) gone += std::hypot(way[i].x - way[i - 1].x, way[i].y - way[i - 1].y);
    if (gone < 0.5 && !last) continue;
    gone = 0.0;
    painter.setPen(QPen(color_, 1.5));
    painter.setBrush(arrow);
    painter.drawEllipse(points[i], 2.4, 2.4);
    painter.setBrush(Qt::NoBrush);
    brush.draw_arrow(points[i], way[i].yaw, (last ? 0.22 : 0.16) * brush.camera().scale(), arrow);
  }
}

}  // namespace srf_viz::qt::map
