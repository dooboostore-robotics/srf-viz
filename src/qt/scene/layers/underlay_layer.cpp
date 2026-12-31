#include "scene/layers/underlay_layer.hpp"

#include <QQuaternion>

#include "scene/scene_brush.hpp"
#include "scene/scene_camera.hpp"
#include "scene/vectors.hpp"

namespace srf_viz::qt::scene {

void UnderlayLayer::paint(const SceneBrush& brush, const Apps&) {
  const auto map = frames_.map();
  if (!map) return;
  const auto& turn = map->rotation;
  QMatrix4x4 pose;
  pose.translate(vector_of(map->translation));
  pose.rotate(QQuaternion(static_cast<float>(turn.w), static_cast<float>(turn.x), static_cast<float>(turn.y), static_cast<float>(turn.z)));
  drawings.draw(brush.painter(), brush.camera().matrix() * pose);
}

}  // namespace srf_viz::qt::scene
