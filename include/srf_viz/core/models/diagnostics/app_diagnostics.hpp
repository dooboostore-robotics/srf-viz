#pragma once
// 로봇 (App) 하나의 진단: 직접 모음 · agg · 전체 상태(toplevel). agg 가 신선하면 그것을, 아니면 직접 모음을 쓴다 (Strategy 고르기).
#include <chrono>
#include <optional>
#include <string>
#include <vector>

#include "srf_engine/msgs.hpp"
#include "srf_viz/core/models/diagnostics/aggregated_diagnostics.hpp"
#include "srf_viz/core/models/diagnostics/raw_diagnostics.hpp"

namespace srf_viz::core {

class AppDiagnostics {
 public:
  using Clock = std::chrono::steady_clock;
  static constexpr std::chrono::seconds kToplevelFresh{5};

  void add_raw(const srf_engine::msgs::DiagnosticArray& array, Clock::time_point now) { raw_.add(array, now); }
  void set_aggregated(const srf_engine::msgs::DiagnosticArray& array, Clock::time_point now) { aggregated_.set(array, now); }
  void set_toplevel(const srf_engine::msgs::DiagnosticStatus& status, Clock::time_point now) {
    toplevel_ = status;
    toplevel_at_ = now;
  }

  // 지금 쓰는 방식
  [[nodiscard]] const DiagnosticsSource& source(Clock::time_point now) const;
  [[nodiscard]] std::vector<DiagnosticsRow> rows(const std::string& app, Clock::time_point now) const {
    return source(now).rows(app, now);
  }
  // 신선한 전체 상태 레벨 (없으면 nullopt)
  [[nodiscard]] std::optional<int> toplevel(Clock::time_point now) const;

 private:
  RawDiagnostics raw_;
  AggregatedDiagnostics aggregated_;
  std::optional<srf_engine::msgs::DiagnosticStatus> toplevel_;
  Clock::time_point toplevel_at_{};
};

}  // namespace srf_viz::core
