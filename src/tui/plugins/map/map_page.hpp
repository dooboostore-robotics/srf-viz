#pragma once
// 지도 탭 (Page): 오른쪽 = 확대 · 축소 · 전체 · 따라가기, 가운데 = 지도 (큰 보기 없음 — 들어오면 지도에 포커스).
// 겹침 켜고 끄기는 왼쪽 Displays 묶음 · 지도 위 보기 도구 줄 (숫자 키) 에 있다.
#include "srf_viz/tui/pages/page.hpp"

namespace srf_viz::core {
class MapScene;
}

namespace srf_viz::features {

class MapPage final : public tui::Page {
 public:
  explicit MapPage(core::MapScene& scene);
  [[nodiscard]] bool focus_main_on_enter() const override { return true; }
};

}  // namespace srf_viz::features
