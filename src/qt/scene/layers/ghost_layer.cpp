#include "scene/layers/ghost_layer.hpp"

#include <optional>
#include <string>

#include "part_painter.hpp"
#include "scene/scene_brush.hpp"
#include "scene/scene_camera.hpp"
#include "srf_viz/qt/robot_model.hpp"
#include "srf_viz/qt/viz_model.hpp"

namespace srf_viz::qt::scene {

void GhostLayer::paint(const SceneBrush& brush, const Apps&) {
  for (const auto& ghost : ghosts_) {
    auto parts = model_.robot_model().visuals([&ghost](const std::string& link) {
      const auto found = ghost.links.find(link);
      return found == ghost.links.end() ? std::nullopt : std::optional(found->second);
    });
    for (auto& part : parts) part.color = ghost.color;
    parts_.draw(brush.painter(), parts, brush.camera().matrix(), brush.camera().view(), 102);
  }
}

}  // namespace srf_viz::qt::scene
