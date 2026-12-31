#include "scene/tools/pose_tool.hpp"

#include <QPainter>

#include <algorithm>
#include <cmath>

#include "scene/scene_brush.hpp"
#include "scene/scene_camera.hpp"

namespace srf_viz::qt::scene {

void PoseTool::choose(Use use) {
  use_ = use;
  dragging_ = false;
  start_.reset();
  now_.reset();
}

std::optional<QVector3D> PoseTool::ground(const ScenePointer& pointer) const { return camera_.screen_to_plane(pointer.at.toPoint(), 0.0F); }

bool PoseTool::press(const ScenePointer& pointer) {
  if (!pointer.left() || use_ == Use::None) return false;
  dragging_ = true;
  start_ = now_ = ground(pointer);
  return true;
}

bool PoseTool::move(const ScenePointer& pointer) {
  if (!dragging_) return false;
  now_ = ground(pointer);
  emit changed();
  return true;
}

bool PoseTool::release(const ScenePointer& pointer) {
  if (!dragging_) return false;
  dragging_ = false;
  if (const auto end = ground(pointer); start_ && end) {
    const double dx = end->x() - start_->x(), dy = end->y() - start_->y();
    emit posed(static_cast<double>(start_->x()), static_cast<double>(start_->y()), dx * dx + dy * dy > 1e-4 ? std::atan2(dy, dx) : 0.0);
  }
  now_.reset();
  if (use_ != Use::Waypoints) emit finished();
  else emit changed();
  return true;
}

void PoseTool::draw(const SceneBrush& brush) const {
  if (!dragging_ || !start_ || !now_) return;
  const QColor color = use_ == Use::Waypoints ? QColor(255, 210, 70, 240) : QColor(80, 235, 145, 240);
  const double dx = static_cast<double>(now_->x() - start_->x()), dy = static_cast<double>(now_->y() - start_->y());
  const double distance = std::hypot(dx, dy), length = std::max(0.6, distance);
  brush.draw_needle(*start_, distance > 0.03 ? std::atan2(dy, dx) : 0.0, {.length = length, .z = 0.03, .head = std::min(0.04, 0.08 * length), .spread = 2.55}, color, 4.0);
  brush.painter().setPen(QPen(color, 2.0));
  brush.draw_dot(QVector3D(start_->x(), start_->y(), 0.03F), 7.0, QColor(color.red(), color.green(), color.blue(), 55));
}

}  // namespace srf_viz::qt::scene
