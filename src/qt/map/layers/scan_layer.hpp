#pragma once

#include "map/app_layer.hpp"

namespace srf_viz::qt::map {

// What the lidar sees
class ScanLayer final : public AppLayer {
 public:
  ScanLayer(VizModel& model, const drawing::Displays& displays) : AppLayer("scan", model, displays) {}

 private:
  void draw(const MapBrush& brush, const std::string& app) override;
};

}  // namespace srf_viz::qt::map
