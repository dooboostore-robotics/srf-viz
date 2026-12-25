#pragma once
// 진단 탭 (Menu): 오른쪽 = 로봇별 묶음 머리 + 진단 줄 (DiagnosticItem), 가운데 큰 보기 = 로봇별 전체 상태 + 고른 줄 상세.
// 새 진단 · 보는 로봇이 바뀌면 (Observer) 또는 1 초마다 (STALE · agg 신선도) 항목을 다시 만들고, 고른 줄은 열쇠로 지킨다. 경로 "diagnostics".
#include <chrono>
#include <string>
#include <vector>

#include "srf_viz/core/models/diagnostics/diagnostics_model.hpp"
#include "srf_viz/core/signal.hpp"
#include "srf_viz/tui/menus/menu.hpp"

namespace srf_viz::tui {
class Ui;
}

namespace srf_viz::features {

class DiagnosticsPage final : public tui::Menu {
 public:
  using Clock = std::chrono::steady_clock;
  static constexpr std::chrono::seconds kRefresh{1};

  DiagnosticsPage(core::DiagnosticsModel& model, tui::Ui& ui);
  [[nodiscard]] tui::Lines center_lines() override;
  void tick() override;

 private:
  void rebuild();
  [[nodiscard]] std::string focused_key();
  void focus_key(const std::string& key);

  core::DiagnosticsModel& model_;
  tui::Ui& ui_;
  std::vector<core::DiagnosticsGroup> groups_;
  bool dirty_ = true;
  Clock::time_point built_at_{};
  core::Connection changed_;
};

}  // namespace srf_viz::features
