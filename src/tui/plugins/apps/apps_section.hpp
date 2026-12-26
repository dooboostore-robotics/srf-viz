#pragma once
// 왼쪽 칸 "Apps" 묶음: srf/apps 를 낸 App 마다 한 줄 "● pak#aaaaaa 로봇 · 방금 ◀ 대상" (○ = 안 들림). Enter = AppItem 과 같다 (open_app).
#include <string>
#include <vector>

#include "srf_viz/core/i18n.hpp"
#include "srf_viz/core/models/apps/app_card.hpp"
#include "srf_viz/tui/panels/section.hpp"

namespace srf_viz::core {
class AppsModel;
class Robots;
class UiPort;
}  // namespace srf_viz::core
namespace srf_viz::tui {
class Window;
}

namespace srf_viz::features {

class AppsSection final : public tui::Section {
 public:
  AppsSection(core::AppsModel& model, core::Robots& robots, tui::Window& window, core::UiPort& ui)
      : Section("apps", i18n::tr_later("srf-viz.common.apps")), model_(model), robots_(robots), window_(window), ui_(ui) {}
  [[nodiscard]] tui::Lines rows() override;
  void activate(std::size_t row) override;

 private:
  core::AppsModel& model_;
  core::Robots& robots_;
  tui::Window& window_;
  core::UiPort& ui_;
  std::vector<core::AppCard> shown_;  // 마지막으로 보인 줄 (Enter 가 가리키는 App)
};

}  // namespace srf_viz::features
