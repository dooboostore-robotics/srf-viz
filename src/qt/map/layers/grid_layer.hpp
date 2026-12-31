#pragma once

#include "map/layer.hpp"

namespace srf_viz::qt::drawing {
class Displays;
}

namespace srf_viz::qt::map {

// Lines of a metre over the whole view
class GridLayer final : public Layer {
 public:
  explicit GridLayer(const drawing::Displays& displays) : displays_(displays) {}
  void paint(const MapBrush& brush, const Apps& apps) override;

 private:
  const drawing::Displays& displays_;
};

}  // namespace srf_viz::qt::map
