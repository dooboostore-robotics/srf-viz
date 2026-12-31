#pragma once

#include <string>
#include <vector>

namespace srf_viz::qt::scene {

class SceneBrush;

// One thing that is drawn in the 3D scene. The view paints its layers in order, the later over the earlier
class SceneLayer {
 public:
  using Apps = std::vector<std::string>;  // the Apps to draw, the reference last

  virtual ~SceneLayer() = default;
  virtual void paint(const SceneBrush& brush, const Apps& apps) = 0;
  virtual void keep_only(const Apps& apps) { (void)apps; }  // what is kept of other Apps between two pictures is forgotten
};

}  // namespace srf_viz::qt::scene
