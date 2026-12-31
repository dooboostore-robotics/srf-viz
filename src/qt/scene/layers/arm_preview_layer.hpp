#pragma once

#include "scene/scene_frames.hpp"
#include "scene/scene_layer.hpp"

namespace srf_viz::qt {
class PartPainter;
struct ArmPreview;
}  // namespace srf_viz::qt

namespace srf_viz::qt::scene {

class ArmTarget;

// What MoveIt plans: the arm as it will stand, the way of its tip, and the target (a handle when it can be dragged)
class ArmPreviewLayer final : public SceneLayer {
 public:
  ArmPreviewLayer(VizModel& model, PartPainter& parts, const ArmTarget& arm) : model_(model), parts_(parts), arm_(arm), frames_(model) {}
  void paint(const SceneBrush& brush, const Apps& apps) override;

 private:
  using Transform = srf_engine::msgs::Transform;
  void draw_robot(const SceneBrush& brush, const Transform& base, const ArmPreview& preview) const;
  static void draw_links(const SceneBrush& brush, const Transform& base, const ArmPreview& preview);
  static void draw_tip_path(const SceneBrush& brush, const Transform& base, const ArmPreview& preview);
  static void draw_target(const SceneBrush& brush, const Transform& target);

  VizModel& model_;
  PartPainter& parts_;
  const ArmTarget& arm_;
  const SceneFrames frames_;
};

}  // namespace srf_viz::qt::scene
