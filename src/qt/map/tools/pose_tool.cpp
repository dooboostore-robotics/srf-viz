#include "map/tools/pose_tool.hpp"

#include <QPainter>

#include <algorithm>
#include <cmath>

#include "map/map_brush.hpp"
#include "map/map_camera.hpp"

namespace srf_viz::qt::map {

void PoseTool::choose(Use use) {
  use_ = use;
  dragging_ = false;
}

bool PoseTool::press(const drawing::Pointer& pointer) {
  if (!pointer.left()) return dragging_;
  cancel();  // the release of the one before never came: nothing goes to where that began
  if (use_ == Use::None || pointer.held != Qt::LeftButton) return false;  // with another button down the map is being dragged
  dragging_ = true;
  start_ = now_ = camera_.to_map(pointer.at);
  emit changed();
  return true;
}

bool PoseTool::move(const drawing::Pointer& pointer) {
  if (!dragging_) return false;
  now_ = camera_.to_map(pointer.at);
  emit changed();
  return true;
}

bool PoseTool::release(const drawing::Pointer& pointer) {
  if (!dragging_ || !pointer.left()) return dragging_;
  dragging_ = false;
  const QPointF way = camera_.to_map(pointer.at) - start_;
  emit posed(start_.x(), start_.y(), QPointF::dotProduct(way, way) > 1e-4 ? std::atan2(way.y(), way.x()) : 0.0);
  if (use_ != Use::Waypoints) emit finished();
  emit changed();
  return true;
}

void PoseTool::cancel() {
  if (!dragging_) return;
  dragging_ = false;
  emit changed();
}

void PoseTool::draw(const MapBrush& brush) const {
  if (!dragging_) return;
  const QColor color = use_ == Use::Goal ? QColor(255, 95, 205, 240) : use_ == Use::Waypoints ? QColor(255, 210, 70, 240) : QColor(80, 235, 145, 240);
  const QPointF way = now_ - start_;
  const double distance = std::hypot(way.x(), way.y()), length = std::max(0.6, distance);
  const double yaw = distance > 0.03 ? std::atan2(way.y(), way.x()) : 0.0;
  const auto& camera = brush.camera();
  auto& painter = brush.painter();
  const QPointF start = camera.to_screen(start_.x(), start_.y());
  const QPointF end = camera.to_screen(start_.x() + std::cos(yaw) * length, start_.y() + std::sin(yaw) * length);
  painter.setPen(QPen(color, 3.0));
  painter.drawLine(start, end);
  brush.draw_head(end, yaw, std::min(0.04 * camera.scale(), 0.15 * length * camera.scale()));
  painter.setBrush(QColor(color.red(), color.green(), color.blue(), 60));
  painter.drawEllipse(start, 6.0, 6.0);
  painter.setBrush(Qt::NoBrush);
}

}  // namespace srf_viz::qt::map
