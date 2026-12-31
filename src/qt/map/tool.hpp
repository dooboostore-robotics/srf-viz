#pragma once

#include "drawing/tool.hpp"

namespace srf_viz::qt::map {

class MapBrush;

// One thing that the mouse does in the 2D view
class Tool : public drawing::Tool {
  Q_OBJECT

 public:
  virtual void draw(const MapBrush& brush) const { (void)brush; }  // what shows only while it is used, over the map
};

}  // namespace srf_viz::qt::map
