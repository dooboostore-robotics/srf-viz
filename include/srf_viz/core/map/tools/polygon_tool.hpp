#pragma once
// 다각형 (영역). Enter / 누르기 꼭짓점 · Backspace 마지막 지우기 · c 닫고 끝내기 (꼭짓점 3 개 이상) (MapTool)
#include <functional>
#include <string>

#include <vector>
#include "srf_viz/core/map/map_tool.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::core {

class PolygonTool final : public MapTool {
 public:
  using Callback = std::function<void(const std::vector<Point2>&)>;
  PolygonTool(std::string title, Color color, Callback on_polygon);

  [[nodiscard]] std::string title() const override { return tr(title_.c_str()); }
  [[nodiscard]] std::string hints() const override { return tr("srf-viz.polygon_tool.enter_corner_backspace_remove_c"); }
  bool on_key(const Key& key, MapScene& scene) override;
  bool on_pointer(const PointerEvent& event, MapScene& scene) override;
  void draw(MapPainter& painter, const MapScene& scene) const override;
  [[nodiscard]] bool finished() const override { return finished_; }

 private:
  bool close();

  std::string title_;
  Color color_;
  Callback on_polygon_;
  std::vector<Point2> points_;
  bool finished_ = false;
};

}  // namespace srf_viz::core
