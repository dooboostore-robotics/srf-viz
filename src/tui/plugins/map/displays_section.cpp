#include "tui/plugins/map/displays_section.hpp"

#include "srf_viz/core/map/map_scene.hpp"

namespace srf_viz::features {

tui::Lines DisplaysSection::rows() {
  tui::Lines out;
  for (const auto& layer : scene_.layers()) {
    out.push_back({std::string(layer->visible() ? "● " : "○ ") + layer->title(), layer->visible() ? core::Tone::Normal : core::Tone::Dim});
  }
  return out;
}

void DisplaysSection::activate(std::size_t row) {
  if (row >= scene_.layers().size()) return;
  core::Layer& layer = *scene_.layers()[row];
  layer.set_visible(!layer.visible());
}

}  // namespace srf_viz::features
