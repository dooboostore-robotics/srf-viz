#pragma once
// 지도 칠하기 (지도 편집). 키: Space 칠하기 · 1 빈 곳 · 2 벽 · 3 모름 · , . 붓 크기. 포인터: 끌며 칠하기 (MapTool)
#include <functional>
#include <string>

#include "srf_viz/core/map/map_grid.hpp"

#include "srf_viz/core/map/map_tool.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::core {

class BrushTool final : public MapTool {
 public:
  using Callback = std::function<void(Point2 center, double radius, Cell value)>;
  explicit BrushTool(Callback on_paint, double radius = 0.15);

  [[nodiscard]] std::string title() const override { return tr("srf-viz.brush_tool.paint"); }
  [[nodiscard]] std::string hints() const override;
  bool on_key(const Key& key, MapScene& scene) override;
  bool on_pointer(const PointerEvent& event, MapScene& scene) override;
  void draw(MapPainter& painter, const MapScene& scene) const override;
  [[nodiscard]] Cell value() const { return value_; }
  [[nodiscard]] double radius() const { return radius_; }

 private:
  Callback on_paint_;
  double radius_;
  Cell value_ = Cell::Occupied;
  bool painting_ = false;
};

// [ ] ±15° · { } ±1° — 방향을 고르는 도구들이 같이 쓴다. 처리했으면 true
bool turn_by_key(const Key& key, double& yaw);

}  // namespace srf_viz::core
