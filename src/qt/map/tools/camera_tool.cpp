#include "map/tools/camera_tool.hpp"

#include "map/map_camera.hpp"

namespace srf_viz::qt::map {

bool CameraTool::press(const drawing::Pointer& pointer) {
  if (dragging() || (!pointer.left() && pointer.button != Qt::MiddleButton)) return dragging();
  button_ = pointer.button;
  emit cursor_changed(Qt::ClosedHandCursor);
  return true;
}

bool CameraTool::move(const drawing::Pointer& pointer) {
  if (!dragging()) return false;
  if (camera_.follow()) emit follow_ended();
  camera_.pan(pointer.by);
  emit changed();
  return true;
}

bool CameraTool::release(const drawing::Pointer& pointer) {
  if (pointer.button != button_) return dragging();
  cancel();
  return true;
}

void CameraTool::cancel() {
  if (!dragging()) return;
  button_ = Qt::NoButton;
  emit cursor_changed(std::nullopt);
}

}  // namespace srf_viz::qt::map
