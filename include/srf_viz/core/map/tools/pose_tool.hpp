#pragma once
// 자세 하나 찍기 (목표 · initialpose). 키: [ ] 15° · { } 1° · Enter 찍기. 포인터: 누른 자리 → 끌어서 방향 → 떼면 찍기 (MapTool)
#include <functional>
#include <optional>
#include <string>

#include "srf_viz/core/map/map_tool.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::core {

class PoseTool final : public MapTool {
 public:
  using Callback = std::function<void(Pose2)>;
  PoseTool(std::string title, Color color, Callback on_pose, bool one_shot = true);

  [[nodiscard]] std::string title() const override { return tr(title_.c_str()); }
  [[nodiscard]] std::string hints() const override;
  bool on_key(const Key& key, MapScene& scene) override;
  bool on_pointer(const PointerEvent& event, MapScene& scene) override;
  void draw(MapPainter& painter, const MapScene& scene) const override;
  [[nodiscard]] bool finished() const override { return finished_; }
  [[nodiscard]] double yaw() const { return yaw_; }

 private:
  void commit(Pose2 pose);

  std::string title_;
  Color color_;
  Callback on_pose_;
  bool one_shot_;
  double yaw_ = 0.0;
  std::optional<Point2> pressed_;  // 포인터로 누른 자리 (끄는 중)
  bool finished_ = false;
};

// 경유점 여럿. 키: Enter 더하기 · Backspace 마지막 지우기 · c 모두 지우기 · g 보내기 · [ ] { } 방향

}  // namespace srf_viz::core
