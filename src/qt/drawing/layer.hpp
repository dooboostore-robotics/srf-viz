#pragma once

#include <string>
#include <vector>

namespace srf_viz::qt::drawing {

// One thing that is drawn in a view. The view paints its layers in order, the later over the earlier. BrushType: what draws there (SceneBrush, MapBrush)
template <class BrushType>
class Layer {
 public:
  using Brush = BrushType;
  using Apps = std::vector<std::string>;  // the Apps to draw, the reference last

  virtual ~Layer() = default;
  virtual void paint(const Brush& brush, const Apps& apps) = 0;
  virtual void keep_only(const Apps& apps) { (void)apps; }  // what is kept of other Apps between two pictures is forgotten
};

}  // namespace srf_viz::qt::drawing
