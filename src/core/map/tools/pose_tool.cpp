#include "srf_viz/core/map/tools/pose_tool.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

#include "srf_viz/core/map/map_scene.hpp"
#include "srf_viz/core/map/tools/tool_support.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::core {

PoseTool::PoseTool(std::string title, Color color, Callback on_pose, bool one_shot)
    : title_(std::move(title)), color_(color), on_pose_(std::move(on_pose)), one_shot_(one_shot) {}

std::string PoseTool::hints() const { return std::string(tr("srf-viz.pose_tool.enter_set")) + kTurnHints; }

void PoseTool::commit(Pose2 pose) {
  if (on_pose_) on_pose_(pose);
  if (one_shot_) finished_ = true;
}

bool PoseTool::on_key(const Key& key, MapScene& scene) {
  if (turn_by_key(key, yaw_)) return true;
  if (key == "enter") {
    const Point2 c = scene.cursor();
    commit({c.x, c.y, yaw_});
    return true;
  }
  return false;
}

bool PoseTool::on_pointer(const PointerEvent& event, MapScene& scene) {
  (void)scene;
  if (event.button != 1) return false;
  switch (event.kind) {
    case PointerEvent::Kind::Press:
      pressed_ = event.world;
      return true;
    case PointerEvent::Kind::Move:
      if (!pressed_) return false;
      yaw_ = heading(*pressed_, event.world, yaw_);
      return true;
    case PointerEvent::Kind::Release:
      if (!pressed_) return false;
      yaw_ = heading(*pressed_, event.world, yaw_);
      commit({pressed_->x, pressed_->y, yaw_});
      pressed_.reset();
      return true;
  }
  return false;
}

void PoseTool::draw(MapPainter& painter, const MapScene& scene) const {
  const Point2 at = pressed_ ? *pressed_ : scene.cursor();
  if (!pressed_ && !scene.crosshair()) return;  // 포인터 화면: 누르기 전에는 그릴 자리가 없다
  painter.arrow({at.x, at.y, yaw_}, 16.0, color_);
}

}  // namespace srf_viz::core
