#pragma once

#include <optional>

#include "scene/scene_frames.hpp"
#include "scene/scene_tool.hpp"
#include "srf_viz/qt/scene/arm_preview.hpp"
#include "srf_viz/qt/tip_handle.hpp"

class QPainter;

namespace srf_viz::qt::scene {

class SceneCamera;

// The target of the arm: a handle at the tip that the mouse drags, turns and opens (TipHandle). It keeps what MoveIt shows of the arm
class ArmTarget final : public SceneTool {
  Q_OBJECT

 public:
  ArmTarget(const VizModel& model, const SceneCamera& camera) : frames_(model), camera_(camera) {}
  void set_preview(ArmPreview preview);
  void clear() { preview_ = {}; }
  [[nodiscard]] const ArmPreview& preview() const { return preview_; }
  void set_interactive(bool on) { interactive_ = on; }
  [[nodiscard]] bool interactive() const { return interactive_; }
  void let_go();  // the handle is another arm's now
  void draw_handle(QPainter& painter) const;

  bool press(const ScenePointer& pointer) override;
  bool move(const ScenePointer& pointer) override;
  bool release(const ScenePointer& pointer) override;
  [[nodiscard]] bool dragging() const override { return held_.has_value(); }
  void cancel() override;

 signals:
  void dragged(const srf_engine::msgs::Transform& target, bool turned);  // base_link. Also once when it is taken hold of, before it moves
  void grip_dragged(double open);                                        // m
  void drag_finished();
  void drag_cancelled();  // the target is where it was before the drag

 private:
  [[nodiscard]] std::optional<TipHandle::Eye> eye() const;  // none = there is no handle
  void drag(const TipHandle::Eye& eye, const ScenePointer& pointer);

  const SceneFrames frames_;
  const SceneCamera& camera_;
  ArmPreview preview_;
  bool interactive_ = false;
  TipHandle handle_;
  std::optional<TipHandle::Part> held_, over_;
  std::optional<srf_engine::msgs::Transform> target_before_;  // before this drag
  std::optional<TipHandle::Grip> grip_before_;
};

}  // namespace srf_viz::qt::scene
