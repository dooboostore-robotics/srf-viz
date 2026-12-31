#pragma once

#include <optional>

#include "scene/scene_frames.hpp"
#include "scene/scene_tool.hpp"
#include "srf_viz/qt/scene/goal_marker.hpp"

namespace srf_viz::qt::scene {

class SceneCamera;

// The goal to drive to: it is placed while the tool is chosen, and its mark can always be dragged. Nothing is sent, that takes Enter (goal_send_requested)
class GoalTool final : public SceneTool {
  Q_OBJECT

 public:
  GoalTool(const VizModel& model, const SceneCamera& camera) : model_(model), frames_(model), camera_(camera) {}
  void choose(bool on) { chosen_ = on; }
  void set_goal(const std::optional<GoalMarker>& goal);
  [[nodiscard]] const std::optional<GoalMarker>& goal() const { return goal_; }

  bool press(const ScenePointer& pointer) override;
  bool move(const ScenePointer& pointer) override;
  bool release(const ScenePointer& pointer) override;
  [[nodiscard]] bool dragging() const override { return drag_ != Drag::None; }
  void cancel() override;  // the goal is again what it was before the drag

 signals:
  void draft_changed();

 private:
  using Transform = srf_engine::msgs::Transform;
  enum class Drag { None, Place, Height, Heading };
  bool take_mark(const Transform& map, const ScenePointer& pointer);
  bool place(const Transform& map, const ScenePointer& pointer);
  void begin(Drag drag, double height);
  void end();
  [[nodiscard]] srf_engine::msgs::Vector3 mark(const Transform& map) const;  // where it is drawn
  [[nodiscard]] std::optional<srf_engine::msgs::Vector3> on_map(const Transform& map, const ScenePointer& pointer, double height) const;

  const VizModel& model_;
  const SceneFrames frames_;
  const SceneCamera& camera_;
  bool chosen_ = false;
  std::optional<GoalMarker> goal_;
  Drag drag_ = Drag::None;
  double height_ = 0.0;               // of the plane that the mouse is on during this drag
  std::optional<GoalMarker> before_;  // the goal before this drag
};

}  // namespace srf_viz::qt::scene
