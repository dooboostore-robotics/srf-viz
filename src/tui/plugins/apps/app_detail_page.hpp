#pragma once
// App 상세 화면 (Menu): 그 App 이 내는 토픽 · 구독 · 서비스, 다른 App 과 겹치면 "! 이름 — A, B 도".
// 열려 있는 동안 kRefresh 마다 AppsModel::detail (작업 스레드 → Task) 로 다시 받는다 — 화면 스레드는 막히지 않는다. 경로 "apps.detail".
#include <chrono>
#include <optional>
#include <string>

#include "srf_viz/core/lifetime.hpp"
#include "srf_viz/core/models/apps/app_detail.hpp"
#include "srf_viz/tui/menus/menu.hpp"

namespace srf_viz::core {
class AppsModel;
}

namespace srf_viz::features {

class AppDetailPage final : public tui::Menu {
 public:
  using Clock = std::chrono::steady_clock;
  static constexpr std::chrono::seconds kRefresh{5};

  AppDetailPage(core::AppsModel& model, std::string id, std::string label);
  [[nodiscard]] std::string title() const override;
  [[nodiscard]] tui::Lines center_lines() override;
  void on_enter() override { request(); }
  void tick() override;

 private:
  void request();

  core::AppsModel& model_;
  std::string id_;
  bool loading_ = false;
  Clock::time_point asked_at_{};
  std::optional<core::AppDetail> detail_;
  core::Lifetime lifetime_;
};

}  // namespace srf_viz::features
