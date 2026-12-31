#include "scene/layers/overlay_layer.hpp"

#include "scene/scene_brush.hpp"
#include "scene/scene_camera.hpp"
#include "scene/vectors.hpp"
#include "srf_engine/math.hpp"

namespace srf_viz::qt::scene {

void OverlayLayer::paint(const SceneBrush& brush, const Apps&) {
  const auto map = frames_.map();
  if (!map) return;
  const std::function<std::optional<QPointF>(double, double, double)> at = [&](double x, double y, double z) {
    return brush.camera().project(vector_of(srf_engine::math::apply(*map, srf_engine::msgs::Vector3{x, y, z})));
  };
  drawings.draw(brush.painter(), at);
  if (names) drawings.draw_one(names, brush.painter(), at);
}

}  // namespace srf_viz::qt::scene
