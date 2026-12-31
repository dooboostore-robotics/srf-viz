#pragma once

#include <QVector3D>

#include <optional>

#include "scene/scene_tool.hpp"

namespace srf_viz::qt::scene {

class SceneCamera;

// A place on the floor and a direction: pressed where it is, dragged to where it looks. For the initial pose, and for goals one after the other
class PoseTool final : public SceneTool {
  Q_OBJECT

 public:
  enum class Use { None, InitialPose, Waypoints };
  explicit PoseTool(const SceneCamera& camera) : camera_(camera) {}
  void choose(Use use);

  bool press(const ScenePointer& pointer) override;
  bool move(const ScenePointer& pointer) override;
  bool release(const ScenePointer& pointer) override;
  [[nodiscard]] bool dragging() const override { return dragging_; }
  void cancel() override;  // nothing is told, the next press begins again
  void draw(const SceneBrush& brush) const override;

 signals:
  void posed(double x, double y, double yaw);  // in the fixed frame
  void finished();                             // the tool has done its one pose

 private:
  [[nodiscard]] std::optional<QVector3D> ground(const ScenePointer& pointer) const;

  const SceneCamera& camera_;
  Use use_ = Use::None;
  bool dragging_ = false;
  std::optional<QVector3D> start_, now_;  // none = the mouse is over the horizon
};

}  // namespace srf_viz::qt::scene
