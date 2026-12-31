#pragma once

#include "scene/scene_layer.hpp"

namespace srf_viz::qt::scene {

class SceneDisplays;

// The squares on the floor
class GridLayer final : public SceneLayer {
 public:
  explicit GridLayer(const SceneDisplays& displays) : displays_(displays) {}
  void paint(const SceneBrush& brush, const Apps& apps) override;

 private:
  const SceneDisplays& displays_;
};

}  // namespace srf_viz::qt::scene
