#include "map/layers/overlay_layer.hpp"

#include "map/map_brush.hpp"
#include "map/map_camera.hpp"

namespace srf_viz::qt::map {

void OverlayLayer::paint(const MapBrush& brush, const Apps&) {
  const auto& camera = brush.camera();
  const std::function<QPointF(double, double)> at = [&camera](double x, double y) { return camera.to_screen(x, y); };
  drawings.draw(brush.painter(), at, camera.scale());
  if (names) drawings.draw_one(names, brush.painter(), at, camera.scale());
}

}  // namespace srf_viz::qt::map
