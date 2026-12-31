#pragma once

#include "map/app_layer.hpp"

namespace srf_viz::qt::map {

// x (red) and y (green) of every TF frame, with the names of the main ones
class AxesLayer final : public AppLayer {
 public:
  AxesLayer(VizModel& model, const drawing::Displays& displays) : AppLayer("axes", model, displays) {}

 private:
  void draw(const MapBrush& brush, const std::string& app) override;
};

}  // namespace srf_viz::qt::map
