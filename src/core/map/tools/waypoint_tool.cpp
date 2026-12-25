#include "srf_viz/core/map/tools/waypoint_tool.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

#include "srf_viz/core/map/map_scene.hpp"
#include "srf_viz/core/map/tools/tool_support.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::core {

WaypointTool::WaypointTool(std::vector<Pose2> initial, Callback on_commit, Snap snap)
    : points_(std::move(initial)), on_commit_(std::move(on_commit)), snap_(std::move(snap)) {}

std::string WaypointTool::hints() const {
  std::string out = tr("srf-viz.waypoint_tool.enter_add_backspace_remove_c");
  if (snap_) out += snapping_ ? tr("srf-viz.waypoint_tool.a_snap_to_the_middle") : tr("srf-viz.waypoint_tool.a_snap_to_the_middle_2");
  return out + kTurnHints;
}

void WaypointTool::add(Point2 at) {
  Point2 p = snapping() ? snap_(at) : at;
  // 가운데로 옮긴 자리가 이미 찍은 점과 겹치면 (넓은 방에서 여러 점이 한 가운데로 모임) 찍은 자리 그대로
  constexpr double kMergeM = 0.3;
  for (const auto& q : points_) {
    if (std::hypot(q.x - p.x, q.y - p.y) < kMergeM) {
      p = at;
      break;
    }
  }
  points_.push_back({p.x, p.y, yaw_});
}

bool WaypointTool::on_key(const Key& key, MapScene& scene) {
  if (turn_by_key(key, yaw_)) return true;
  if (key == "enter") {
    add(scene.cursor());
    return true;
  }
  if (key == "a" && snap_) {
    snapping_ = !snapping_;
    return true;
  }
  if (key == "backspace") {
    if (!points_.empty()) points_.pop_back();
    return true;
  }
  if (key == "c") {
    points_.clear();
    return true;
  }
  if (key == "g") {
    if (on_commit_) on_commit_(points_);
    return true;
  }
  return false;
}

bool WaypointTool::on_pointer(const PointerEvent& event, MapScene& scene) {
  (void)scene;
  if (event.button == 3 && event.kind == PointerEvent::Kind::Press) {
    if (!points_.empty()) points_.pop_back();
    return true;
  }
  if (event.button != 1) return false;
  if (event.kind == PointerEvent::Kind::Press) {
    pressed_ = event.world;
    return true;
  }
  if (!pressed_) return false;
  yaw_ = heading(*pressed_, event.world, yaw_);
  if (event.kind == PointerEvent::Kind::Release) {
    add(*pressed_);
    pressed_.reset();
  }
  return true;
}

void WaypointTool::draw(MapPainter& painter, const MapScene& scene) const {
  std::vector<Point2> line;
  for (std::size_t i = 0; i < points_.size(); ++i) {
    const auto& p = points_[i];
    line.push_back(p.point());
    painter.arrow(p, 6.0, palette::kWaypoint);
    painter.dot(p.point(), palette::kWaypoint, 1.5);
    painter.text(p.point(), std::to_string(i + 1), palette::kWaypoint);
  }
  painter.polyline(line, palette::kWaypoint, 1.0);
  if (pressed_) {
    painter.arrow({pressed_->x, pressed_->y, yaw_}, 12.0, palette::kWaypoint);
  } else if (scene.crosshair()) {
    const Point2 c = scene.cursor();
    painter.arrow({c.x, c.y, yaw_}, 12.0, palette::kCursor);
  }
}

}  // namespace srf_viz::core
