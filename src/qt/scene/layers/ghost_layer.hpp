#pragma once

#include <utility>
#include <vector>

#include "scene/scene_layer.hpp"
#include "srf_viz/qt/scene/ghost.hpp"

namespace srf_viz::qt {
class PartPainter;
class VizModel;
}  // namespace srf_viz::qt

namespace srf_viz::qt::scene {

// See-through robots over the real one
class GhostLayer final : public SceneLayer {
 public:
  GhostLayer(VizModel& model, PartPainter& parts) : model_(model), parts_(parts) {}
  void set_ghosts(std::vector<Ghost> ghosts) { ghosts_ = std::move(ghosts); }
  void paint(const SceneBrush& brush, const Apps& apps) override;

 private:
  VizModel& model_;
  PartPainter& parts_;
  std::vector<Ghost> ghosts_;
};

}  // namespace srf_viz::qt::scene
