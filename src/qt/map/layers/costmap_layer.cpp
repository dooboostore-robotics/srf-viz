#include "map/layers/costmap_layer.hpp"

#include <QPainter>

#include <algorithm>
#include <utility>

#include "map/map_brush.hpp"
#include "srf_viz/qt/costmap_color.hpp"
#include "srf_viz/qt/viz_model.hpp"

namespace srf_viz::qt::map {

CostmapLayer::CostmapLayer(std::string key, Grid grid, double opacity, VizModel& model, const drawing::Displays& displays) : AppLayer(std::move(key), model, displays), grid_(grid), opacity_(opacity) {}

void CostmapLayer::keep_only(const Apps& apps) {
  std::erase_if(costs_, [&](const auto& kept) { return std::ranges::find(apps, kept.first) == apps.end(); });
}

void CostmapLayer::draw(const MapBrush& brush, const std::string& app) {
  brush.painter().setOpacity(opacity_);
  costs_.try_emplace(app, costmap_color).first->second.draw(brush, (model_.*grid_)());
  brush.painter().setOpacity(1.0);
}

}  // namespace srf_viz::qt::map
