#pragma once

#include <memory>

#include "scene/app_layer.hpp"
#include "srf_engine/msgs.hpp"

namespace srf_viz::qt::scene {

// The map: of every App, or the one on the floor for all of them (VizModel::floor_map)
class MapLayer final : public AppLayer {
 public:
  MapLayer(VizModel& model, const SceneDisplays& displays) : AppLayer("map", model, displays) {}
  void paint(const SceneBrush& brush, const Apps& apps) override;

 private:
  using Grid = std::shared_ptr<const srf_engine::msgs::OccupancyGrid>;
  void draw(const SceneBrush& brush, const std::string& app) override;
  void draw_grid(const SceneBrush& brush, const Grid& grid) const;
  [[nodiscard]] Grid now() const;
};

}  // namespace srf_viz::qt::scene
