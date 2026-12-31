#pragma once

#include "map/tool.hpp"

namespace srf_viz::qt::map {

class MapCamera;

// Move the map (left or middle button, until that one is let go). It takes what no other tool wants
class CameraTool final : public Tool {
  Q_OBJECT

 public:
  explicit CameraTool(MapCamera& camera) : camera_(camera) {}
  [[nodiscard]] bool dragging() const override { return button_ != Qt::NoButton; }

  bool press(const drawing::Pointer& pointer) override;
  bool move(const drawing::Pointer& pointer) override;
  bool release(const drawing::Pointer& pointer) override;
  void cancel() override;

 signals:
  void follow_ended();  // it was dragged away, as in the web

 private:
  MapCamera& camera_;
  Qt::MouseButton button_ = Qt::NoButton;  // that began it
};

}  // namespace srf_viz::qt::map
