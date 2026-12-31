#include "scene/tools/arm_target.hpp"

#include <utility>

#include "scene/scene_camera.hpp"

namespace srf_viz::qt::scene {

void ArmTarget::set_preview(ArmPreview preview) {
  preview_ = std::move(preview);
  handle_.turns = preview_.turns;
}

void ArmTarget::let_go() {
  held_.reset();
  over_.reset();
}

std::optional<TipHandle::Eye> ArmTarget::eye() const {
  const auto base = interactive_ && preview_.target ? frames_.frame("base_link") : std::nullopt;
  return base ? std::optional(camera_.eye(*base)) : std::nullopt;
}

void ArmTarget::draw_handle(QPainter& painter) const {
  if (const auto seen = eye()) handle_.draw(painter, *seen, *preview_.target, preview_.grip, held_ ? held_ : over_, preview_.target_label);
}

bool ArmTarget::press(const ScenePointer& pointer) {
  const auto seen = pointer.left() ? eye() : std::nullopt;
  if (!seen) return false;
  held_ = handle_.pick(*seen, *preview_.target, preview_.grip, pointer.at);
  if (!held_) return false;
  target_before_ = preview_.target, grip_before_ = preview_.grip;
  emit dragged(*preview_.target, false);  // what is seen is what is dragged, also when another screen gave the target
  return true;
}

bool ArmTarget::move(const ScenePointer& pointer) {
  const auto seen = eye();
  if (held_) {
    if (seen) drag(*seen, pointer);
    return true;
  }
  if (!seen) return false;
  if (const auto over = pointer.held == Qt::NoButton ? handle_.pick(*seen, *preview_.target, preview_.grip, pointer.at) : std::nullopt; over != over_) {
    over_ = over;
    emit cursor_changed(over ? Qt::OpenHandCursor : Qt::ArrowCursor);
    emit changed();
  }
  return false;
}

void ArmTarget::drag(const TipHandle::Eye& eye, const ScenePointer& pointer) {
  if (held_->kind == TipHandle::Kind::Finger) {
    if (!preview_.grip) return;
    preview_.grip->open = handle_.open(eye, *preview_.target, *preview_.grip, held_->which, pointer.by);
    emit changed();
    emit grip_dragged(preview_.grip->open);
    return;
  }
  const QPoint now = pointer.at.toPoint();
  preview_.target = handle_.drag(eye, *preview_.target, *held_, now - pointer.by, now);
  emit changed();
  emit dragged(*preview_.target, held_->kind == TipHandle::Kind::Ring);
}

bool ArmTarget::release(const ScenePointer& pointer) {
  if (!held_ || !pointer.left()) return false;
  held_.reset();
  emit drag_finished();
  return true;
}

void ArmTarget::cancel() {
  if (!held_) return;
  held_.reset();
  preview_.target = target_before_, preview_.grip = grip_before_;
  emit changed();
  emit drag_cancelled();
}

}  // namespace srf_viz::qt::scene
