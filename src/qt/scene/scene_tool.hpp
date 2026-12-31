#pragma once

#include "drawing/tool.hpp"
#include "scene/scene_pointer.hpp"

namespace srf_viz::qt::scene {

class SceneBrush;

// One thing that the mouse does in the 3D scene
class SceneTool : public drawing::Tool {
  Q_OBJECT

 public:
  virtual void draw(const SceneBrush& brush) const { (void)brush; }  // what shows only while it is used, over the scene
};

}  // namespace srf_viz::qt::scene
