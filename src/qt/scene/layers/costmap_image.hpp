#pragma once

#include "drawing/grid_image.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_viz/qt/costmap_color.hpp"

namespace srf_viz::qt::scene {

class SceneBrush;

// The costs of a costmap as a picture that lies on the floor
class CostmapImage {
 public:
  using Grid = drawing::GridImage::Grid;
  void show(const Grid& grid) { costs_.show(grid); }
  void draw(const SceneBrush& brush, const srf_engine::msgs::Transform& corner) const;  // corner: where its first cell begins

 private:
  drawing::GridImage costs_{costmap_color};
};

}  // namespace srf_viz::qt::scene
