#pragma once
// Apps 탭 (Menu): 오른쪽 = srf/apps 를 낸 모든 App (AppItem — Enter 로 ★ 기준 · 지도 · 상세), 가운데 큰 보기 = 요약 + 고른 App 카드.
// 새 보고가 오면 (Observer) 또는 1 초마다 (나이 · 멈춤 · 잊기) 항목을 다시 만들고, 고른 App 은 id 로 지킨다. 경로 "apps".
#include <chrono>
#include <string>
#include <vector>

#include "srf_viz/core/models/apps/apps_model.hpp"
#include "srf_viz/core/lifetime.hpp"
#include "srf_viz/core/signal.hpp"
#include "srf_viz/tui/menus/menu.hpp"

namespace srf_viz::core {
class Robots;
class UiPort;
}
namespace srf_viz::tui {
class Window;
}

namespace srf_viz::features {

class AppsPage final : public tui::Menu {
 public:
  using Clock = std::chrono::steady_clock;
  static constexpr std::chrono::seconds kRefresh{1};

  AppsPage(core::AppsModel& model, core::Robots& apps, tui::Window& window, core::UiPort& ui);
  [[nodiscard]] tui::Lines center_lines() override;
  void tick() override;

 private:
  void rebuild();
  void find();
  void ask();                                                  // "나에게 붙여줘": 부탁할 App 고르기
  void ask_typed(const std::string& name, const std::string& address);  // 주소 (와 공개키) 적기
  void ask(srf_engine::net::PeerServer app);
  [[nodiscard]] std::string focused_id();

  core::AppsModel& model_;
  core::Robots& apps_;
  tui::Window& window_;
  core::UiPort& ui_;
  std::size_t count_ = 0;
  std::size_t stale_ = 0;
  bool dirty_ = true;
  Clock::time_point built_at_{};
  core::Connection changed_;
  core::Connection apps_changed_;  // 대상 표시
  bool finding_ = false;
  bool asking_ = false;
  std::vector<std::string> found_;  // 로봇 찾기: 찾았는데 안 들리는 App 줄
  core::Lifetime lifetime_;
};

}  // namespace srf_viz::features
