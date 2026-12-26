#pragma once
// 왼쪽 칸 "Displays" 묶음 (웹 viz 의 Displays 패널): 지도 겹침마다 한 줄 "● 점유 지도", Enter = 켜고 끄기.
// 겹침 목록은 지도에 든 것을 그대로 (플러그인이 더한 경로 · costmap 도). 처음엔 접어 둔다 (왼쪽의 중심은 토픽 · App).
#include "srf_viz/core/i18n.hpp"
#include "srf_viz/tui/panels/section.hpp"

namespace srf_viz::core {
class MapScene;
}

namespace srf_viz::features {

class DisplaysSection final : public tui::Section {
 public:
  explicit DisplaysSection(core::MapScene& scene) : Section("displays", i18n::tr_later("srf-viz.common.displays"), true), scene_(scene) {}
  [[nodiscard]] tui::Lines rows() override;
  void activate(std::size_t row) override;

 private:
  core::MapScene& scene_;
};

}  // namespace srf_viz::features
