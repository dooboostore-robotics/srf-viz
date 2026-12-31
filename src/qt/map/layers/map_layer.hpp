#pragma once

#include <map>
#include <string>

#include "map/app_layer.hpp"
#include "map/layers/grid_picture.hpp"

namespace srf_viz::qt::map {

// The map: of every App, or the one on the floor for all of them (VizModel::floor_map)
class MapLayer final : public AppLayer {
 public:
  MapLayer(VizModel& model, const drawing::Displays& displays);
  void paint(const MapBrush& brush, const Apps& apps) override;
  void keep_only(const Apps& apps) override;

 private:
  void draw(const MapBrush& brush, const std::string& app) override;
  [[nodiscard]] drawing::GridImage::Grid now() const;

  std::map<std::string, GridPicture> maps_;  // of every App
  GridPicture floor_;
};

}  // namespace srf_viz::qt::map
