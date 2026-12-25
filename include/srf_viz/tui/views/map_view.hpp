#pragma once
// 지도 부품 (가운데 기본 보기): core::MapScene 을 DotMapPainter 로 그리고 키를 넘긴다.
// 맨 위 줄 = 십자선 좌표 · 축척 · 도구, 둘째 줄 = 보기 도구 (겹침 빠른 켜고 끄기 "1●점유 지도 2○…" — 숫자 키).
#include "srf_viz/core/map/map_scene.hpp"
#include "srf_viz/tui/views/view.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::tui {

class MapView final : public View {
 public:
  explicit MapView(core::MapScene& scene) : scene_(scene) {}

  [[nodiscard]] std::string hints() const override { return scene_.hints() + " · " + tr("srf-viz.map.digits_layers"); }
  // 도구 · 지도가 먼저, 못 받은 숫자 1-9 = 그 번째 겹침 켜고 끄기
  bool on_key(const core::Key& key) override;
  [[nodiscard]] ftxui::Element render(const RenderContext& context) override;
  [[nodiscard]] core::MapScene& scene() { return scene_; }

 private:
  core::MapScene& scene_;
};

}  // namespace srf_viz::tui
