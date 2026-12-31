#include "scene/layers/costmap_layer.hpp"

#include <QPainter>

#include <algorithm>
#include <utility>

#include "scene/scene_brush.hpp"
#include "srf_viz/qt/viz_model.hpp"

namespace srf_viz::qt::scene {

CostmapLayer::CostmapLayer(std::string key, Grid grid, Cloud voxels, double opacity, VizModel& model, const SceneDisplays& displays)
    : AppLayer(std::move(key), model, displays), grid_(grid), voxels_(voxels), opacity_(opacity) {}

void CostmapLayer::keep_only(const Apps& apps) {
  std::erase_if(apps_, [&](const auto& kept) { return std::ranges::find(apps, kept.first) == apps.end(); });
}

void CostmapLayer::draw(const SceneBrush& brush, const std::string& app) {
  auto& kept = apps_[app];
  if (const auto grid = (model_.*grid_)()) {
    kept.image.show(grid);
    brush.painter().setOpacity(opacity_);
    if (const auto corner = frames_.corner(*grid)) kept.image.draw(brush, *corner);
    brush.painter().setOpacity(1.0);
  }
  if (const auto cloud = (model_.*voxels_)()) {
    kept.voxels.show(cloud);
    if (const auto frame = frames_.frame(cloud->header.frame_id)) kept.voxels.draw(brush, *frame, displays_.point_scale());
  }
}

}  // namespace srf_viz::qt::scene
