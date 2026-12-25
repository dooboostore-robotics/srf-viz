#pragma once
// 경유점 찍기 (MapTool). 키: 십자선 자리에 더하기 · 포인터: 왼쪽 누르고 끌어 더하기 · 오른쪽 마지막 지우기.
// 찍은 자리를 옮기는 방법 (Snap — 보통 CenterSnap 으로 벽 사이 가운데로) 을 받으면 a 로 켜고 끈다
#include <functional>
#include <optional>
#include <string>

#include <vector>
#include "srf_viz/core/map/map_tool.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::core {

class WaypointTool final : public MapTool {
 public:
  using Callback = std::function<void(const std::vector<Pose2>&)>;
  using Snap = std::function<Point2(Point2)>;
  WaypointTool(std::vector<Pose2> initial, Callback on_commit, Snap snap = {});

  [[nodiscard]] std::string title() const override { return tr("srf-viz.waypoint_tool.waypoints"); }
  [[nodiscard]] std::string hints() const override;
  bool on_key(const Key& key, MapScene& scene) override;
  bool on_pointer(const PointerEvent& event, MapScene& scene) override;
  void draw(MapPainter& painter, const MapScene& scene) const override;
  [[nodiscard]] const std::vector<Pose2>& points() const { return points_; }
  [[nodiscard]] bool snapping() const { return snap_ && snapping_; }

 private:
  std::vector<Pose2> points_;
  void add(Point2 at);

  Callback on_commit_;
  Snap snap_;
  bool snapping_ = true;
  double yaw_ = 0.0;
  std::optional<Point2> pressed_;
};

}  // namespace srf_viz::core
