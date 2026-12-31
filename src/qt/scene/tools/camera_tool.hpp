#pragma once

#include "scene/scene_tool.hpp"

namespace srf_viz::qt::scene {

class SceneCamera;

// Look around (left) or along (with Shift, or the right or middle button). It takes what no other tool wants
class CameraTool final : public SceneTool {
  Q_OBJECT

 public:
  explicit CameraTool(SceneCamera& camera) : camera_(camera) {}
  bool press(const ScenePointer& pointer) override;
  bool move(const ScenePointer& pointer) override;
  bool release(const ScenePointer& pointer) override;
  [[nodiscard]] bool dragging() const override { return button_ != Qt::NoButton; }
  void cancel() override;

 signals:
  void follow_ended();  // it was dragged away, as in the web

 private:
  SceneCamera& camera_;
  Qt::MouseButton button_ = Qt::NoButton;  // that began it: a second one does nothing
  bool panning_ = false;                   // else around
};

}  // namespace srf_viz::qt::scene
