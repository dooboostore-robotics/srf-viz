#pragma once
// 점 하나 (마커). Enter / 누르기 (MapTool)
#include <functional>
#include <string>

#include "srf_viz/core/map/map_tool.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::core {

class PointTool final : public MapTool {
 public:
  using Callback = std::function<void(Point2)>;
  PointTool(std::string title, Color color, Callback on_point, bool one_shot = true);

  [[nodiscard]] std::string title() const override { return tr(title_.c_str()); }
  [[nodiscard]] std::string hints() const override { return tr("srf-viz.point_tool.enter_set"); }
  bool on_key(const Key& key, MapScene& scene) override;
  bool on_pointer(const PointerEvent& event, MapScene& scene) override;
  void draw(MapPainter& painter, const MapScene& scene) const override;
  [[nodiscard]] bool finished() const override { return finished_; }

 private:
  std::string title_;
  Color color_;
  Callback on_point_;
  bool one_shot_;
  bool finished_ = false;
};

}  // namespace srf_viz::core
