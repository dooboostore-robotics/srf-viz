#pragma once

#include <map>
#include <string>

#include "map/app_layer.hpp"
#include "map/layers/grid_picture.hpp"

namespace srf_viz::qt::map {

// The global or the local costmap. The map shows through
class CostmapLayer final : public AppLayer {
 public:
  using Grid = drawing::GridImage::Grid (VizModel::*)() const;
  CostmapLayer(std::string key, Grid grid, double opacity, VizModel& model, const drawing::Displays& displays);
  void keep_only(const Apps& apps) override;

 private:
  void draw(const MapBrush& brush, const std::string& app) override;

  const Grid grid_;
  const double opacity_;
  std::map<std::string, GridPicture> costs_;  // of every App
};

}  // namespace srf_viz::qt::map
