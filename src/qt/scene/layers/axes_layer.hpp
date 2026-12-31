#pragma once

#include "scene/app_layer.hpp"

namespace srf_viz::qt::scene {

// The axes of the fixed frame and, with "tf", of every frame ("frame_names": with its name)
class AxesLayer final : public AppLayer {
 public:
  AxesLayer(VizModel& model, const SceneDisplays& displays) : AppLayer("axes", model, displays) {}

 private:
  void draw(const SceneBrush& brush, const std::string& app) override;
};

}  // namespace srf_viz::qt::scene
