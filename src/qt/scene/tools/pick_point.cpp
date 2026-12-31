#include "scene/tools/pick_point.hpp"

#include <utility>

#include "scene/scene_camera.hpp"
#include "scene/vectors.hpp"
#include "srf_engine/math.hpp"

namespace srf_viz::qt::scene {

void PickPoint::ask(Pick pick) {
  if (pick_) std::exchange(pick_, nullptr)(std::nullopt);
  pick_ = std::move(pick);
  emit cursor_changed(pick_ ? Qt::CrossCursor : Qt::ArrowCursor);
}

bool PickPoint::press(const ScenePointer& pointer) {
  if (!pointer.left() || !pick_) return false;
  const auto map = frames_.map();
  const auto ground = camera_.screen_to_plane(pointer.at.toPoint(), 0.0F);
  if (!map || !ground) return false;
  const auto p = srf_engine::math::apply(srf_engine::math::inverse(*map), srf_engine::msgs::Vector3{ground->x(), ground->y(), 0.0});
  emit cursor_changed(std::nullopt);
  std::exchange(pick_, nullptr)(QPointF(p.x, p.y));
  return true;
}

}  // namespace srf_viz::qt::scene
