#pragma once

#include "drawing/grid_image.hpp"

namespace srf_viz::qt::map {

class MapBrush;

// A map or a costmap where it lies. One of another frame than the map is not drawn
class GridPicture {
 public:
  explicit GridPicture(drawing::GridImage::Color color) : cells_(color) {}
  void draw(const MapBrush& brush, const drawing::GridImage::Grid& grid);

 private:
  drawing::GridImage cells_;
};

}  // namespace srf_viz::qt::map
