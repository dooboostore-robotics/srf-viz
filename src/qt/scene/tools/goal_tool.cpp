#include "scene/tools/goal_tool.hpp"

#include <algorithm>
#include <cmath>

#include "scene/scene_camera.hpp"
#include "scene/vectors.hpp"
#include "srf_engine/math.hpp"
#include "srf_viz/qt/viz_model.hpp"

namespace srf_viz::qt::scene {

using srf_engine::msgs::Vector3;

void GoalTool::set_goal(const std::optional<GoalMarker>& goal) {
  goal_ = goal;
  end();
}

void GoalTool::begin(Drag drag, double height) {
  drag_ = drag;
  height_ = height;
  emit draft_changed();
  emit changed();
}

void GoalTool::end() {
  drag_ = Drag::None;
  emit draft_changed();
  emit changed();
}

Vector3 GoalTool::mark(const Transform& map) const { return srf_engine::math::apply(map, Vector3{goal_->x, goal_->y, goal_->drawn_height()}); }

std::optional<Vector3> GoalTool::on_map(const Transform& map, const ScenePointer& pointer, double height) const {
  const auto at = camera_.screen_to_plane(pointer.at.toPoint(), static_cast<float>(height));
  if (!at) return std::nullopt;
  return srf_engine::math::apply(srf_engine::math::inverse(map), Vector3{at->x(), at->y(), at->z()});
}

bool GoalTool::press(const ScenePointer& pointer) {
  if (!pointer.left() || !(goal_ || chosen_)) return false;
  const auto map = frames_.map();
  return map && (take_mark(*map, pointer) || place(*map, pointer));
}

// 표식을 잡았다: 옮기기 · Shift 높이 · Ctrl 방향
bool GoalTool::take_mark(const Transform& map, const ScenePointer& pointer) {
  if (!goal_) return false;
  const auto drawn = mark(map);
  const auto at = camera_.project(vector_of(drawn));
  if (!at || std::hypot(at->x() - pointer.at.x(), at->y() - pointer.at.y()) >= 14.0) return false;
  before_ = goal_;
  goal_->draft = true;
  begin(pointer.keys & Qt::ShiftModifier ? Drag::Height : pointer.keys & Qt::ControlModifier ? Drag::Heading : Drag::Place, drawn.z);
  return true;
}

// 누른 곳 = 로봇의 지금 높이 평면 위의 자리, 끌면 방향. 놓아 둔 목표가 있으면 표식만 잡힌다
bool GoalTool::place(const Transform& map, const ScenePointer& pointer) {
  if (!chosen_ || (goal_ && goal_->draft)) return false;
  const auto body = model_.pose_in_fixed("base_link");  // 몸의 높이 (base_footprint 는 바닥이다)
  const double height = body ? body->pose.position.z : 0.0;
  const auto at = on_map(map, pointer, height);
  if (!at) return false;
  before_ = goal_;
  goal_ = GoalMarker{at->x, at->y, std::max(0.0, at->z), 0.0, true};
  begin(Drag::Heading, height);
  return true;
}

bool GoalTool::move(const ScenePointer& pointer) {
  if (drag_ == Drag::None || !goal_) return false;
  const auto map = frames_.map();
  if (!map) return true;
  if (drag_ == Drag::Height) {
    goal_->z = std::clamp(goal_->z - static_cast<double>(pointer.by.y()) * camera_.distance() * 0.0015, 0.0, 10.0);
  } else if (const auto at = on_map(*map, pointer, height_)) {
    if (drag_ == Drag::Place) goal_->x = at->x, goal_->y = at->y;
    else if (std::hypot(at->x - goal_->x, at->y - goal_->y) > 0.05) goal_->yaw = std::atan2(at->y - goal_->y, at->x - goal_->x);
  }
  emit changed();
  return true;
}

// 놓아도 보내지 않는다: 자리 · 높이 · 방향을 맞춘 뒤 Enter (goal_send_requested) 로 보낸다
bool GoalTool::release(const ScenePointer& pointer) {
  if (drag_ == Drag::None || !pointer.left()) return false;
  end();
  return true;
}

void GoalTool::cancel() {
  if (drag_ != Drag::None) set_goal(before_);
}

}  // namespace srf_viz::qt::scene
