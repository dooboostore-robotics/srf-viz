#pragma once

#include <map>
#include <string>

#include "scene/app_layer.hpp"
#include "scene/layers/costmap_image.hpp"
#include "scene/layers/costmap_voxels.hpp"

namespace srf_viz::qt::scene {

// The global or the local costmap: its costs on the floor and, with a voxel_layer, the points of its heights
class CostmapLayer final : public AppLayer {
 public:
  using Grid = CostmapImage::Grid (VizModel::*)() const;
  using Cloud = CostmapVoxels::Cloud (VizModel::*)() const;
  CostmapLayer(std::string key, Grid grid, Cloud voxels, double opacity, VizModel& model, const SceneDisplays& displays);
  void keep_only(const Apps& apps) override;

 private:
  void draw(const SceneBrush& brush, const std::string& app) override;

  struct Kept {
    CostmapImage image;
    CostmapVoxels voxels;
  };
  const Grid grid_;
  const Cloud voxels_;
  const double opacity_;
  std::map<std::string, Kept> apps_;
};

}  // namespace srf_viz::qt::scene
