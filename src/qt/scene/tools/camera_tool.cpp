#include "scene/tools/camera_tool.hpp"

#include "scene/scene_camera.hpp"

namespace srf_viz::qt::scene {

bool CameraTool::press(const ScenePointer& pointer) {
  if (button_ != Qt::NoButton || !(pointer.left() || pointer.button == Qt::RightButton || pointer.button == Qt::MiddleButton)) return true;
  button_ = pointer.button;
  panning_ = !pointer.left() || pointer.keys & Qt::ShiftModifier;
  return true;
}

bool CameraTool::move(const ScenePointer& pointer) {
  if (button_ == Qt::NoButton) return false;
  if (panning_) {
    camera_.pan(pointer.by);
    if (camera_.follow()) emit follow_ended();
  } else {
    camera_.orbit(pointer.by);
  }
  emit changed();
  return true;
}

bool CameraTool::release(const ScenePointer& pointer) {
  if (pointer.button == button_) cancel();
  return true;
}

void CameraTool::cancel() { button_ = Qt::NoButton; }

}  // namespace srf_viz::qt::scene
