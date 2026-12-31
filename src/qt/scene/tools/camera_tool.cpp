#include "scene/tools/camera_tool.hpp"

#include "scene/scene_camera.hpp"

namespace srf_viz::qt::scene {

bool CameraTool::press(const ScenePointer& pointer) {
  if (pointer.left() && !(pointer.keys & Qt::ShiftModifier)) orbiting_ = true;
  else if (pointer.left() || pointer.button == Qt::RightButton || pointer.button == Qt::MiddleButton) panning_ = true;
  return true;
}

bool CameraTool::move(const ScenePointer& pointer) {
  if (orbiting_) {
    camera_.orbit(pointer.by);
  } else if (panning_) {
    camera_.pan(pointer.by);
    if (camera_.follow()) emit follow_ended();
  } else {
    return false;
  }
  emit changed();
  return true;
}

bool CameraTool::release(const ScenePointer&) {
  cancel();
  return true;
}

void CameraTool::cancel() {
  orbiting_ = false;
  panning_ = false;
}

}  // namespace srf_viz::qt::scene
