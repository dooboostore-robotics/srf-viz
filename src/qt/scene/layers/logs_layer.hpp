#pragma once

#include "scene/scene_layer.hpp"

namespace srf_viz::qt {
class VizModel;
}

namespace srf_viz::qt::scene {

class SceneDisplays;

// The last lines of rosout, at the bottom
class LogsLayer final : public SceneLayer {
 public:
  LogsLayer(const VizModel& model, const SceneDisplays& displays) : model_(model), displays_(displays) {}
  void paint(const SceneBrush& brush, const Apps& apps) override;

 private:
  const VizModel& model_;
  const SceneDisplays& displays_;
};

}  // namespace srf_viz::qt::scene
