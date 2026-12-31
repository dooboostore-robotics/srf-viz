#pragma once

#include <QPointF>

#include "map/tool.hpp"

namespace srf_viz::qt::map {

class MapCamera;

// A place on the map and a direction: pressed where it is, dragged to where it looks. For the initial pose, a goal, and goals one after the other.
// Only the left button ends what it began, and a view that loses the keyboard meanwhile sends nothing
class PoseTool final : public Tool {
  Q_OBJECT

 public:
  enum class Use { None, InitialPose, Goal, Waypoints };
  explicit PoseTool(const MapCamera& camera) : camera_(camera) {}
  void choose(Use use);
  [[nodiscard]] bool dragging() const override { return dragging_; }

  bool press(const drawing::Pointer& pointer) override;
  bool move(const drawing::Pointer& pointer) override;
  bool release(const drawing::Pointer& pointer) override;
  void cancel() override;
  void draw(const MapBrush& brush) const override;

 signals:
  void posed(double x, double y, double yaw);  // on the map
  void finished();                             // the tool has done its one pose

 private:
  const MapCamera& camera_;
  Use use_ = Use::None;
  bool dragging_ = false;
  QPointF start_, now_;  // on the map
};

}  // namespace srf_viz::qt::map
