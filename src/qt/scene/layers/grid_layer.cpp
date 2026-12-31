#include "scene/layers/grid_layer.hpp"

#include "scene/scene_brush.hpp"
#include "scene/scene_displays.hpp"

namespace srf_viz::qt::scene {

void GridLayer::paint(const SceneBrush& brush, const Apps&) {
  if (!displays_.on("grid")) return;
  // 1 m, the two through the origin a little brighter (web draw3dGrid)
  constexpr int kExtent = 5;
  for (int i = -kExtent; i <= kExtent; ++i) {
    const QColor color(i == 0 ? "#2a3850" : "#141c27");
    const auto at = static_cast<float>(i), end = static_cast<float>(kExtent);
    brush.draw_line(QVector3D(at, -end, 0.0F), QVector3D(at, end, 0.0F), color);
    brush.draw_line(QVector3D(-end, at, 0.0F), QVector3D(end, at, 0.0F), color);
  }
}

}  // namespace srf_viz::qt::scene
