#include "map/tools/pick_point.hpp"

#include <utility>

#include "map/map_camera.hpp"

namespace srf_viz::qt::map {

void PickPoint::ask(Pick pick) {
  if (pick_) std::exchange(pick_, nullptr)(std::nullopt);
  pick_ = std::move(pick);
  emit cursor_changed(pick_ ? Qt::CrossCursor : Qt::ArrowCursor);
}

bool PickPoint::press(const drawing::Pointer& pointer) {
  if (!pointer.left() || !pick_ || !camera_.has_map()) return false;
  emit cursor_changed(std::nullopt);
  std::exchange(pick_, nullptr)(camera_.to_map(pointer.at));
  return true;
}

}  // namespace srf_viz::qt::map
