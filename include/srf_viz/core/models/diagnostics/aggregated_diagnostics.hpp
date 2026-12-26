#pragma once
// diagnostic_aggregator 결과 (diagnostics_agg) (Strategy). kFresh 안에 왔을 때만 쓴다.
// 순서: "/<그룹>" 요약 다음에 "/<그룹>/<이름>" 항목들 → depth 0 · 1.
#include <chrono>
#include <optional>
#include <string>
#include <vector>

#include "srf_engine/msgs.hpp"
#include "srf_viz/core/models/diagnostics/diagnostics_source.hpp"

namespace srf_viz::core {

class AggregatedDiagnostics final : public DiagnosticsSource {
 public:
  static constexpr std::chrono::seconds kFresh{5};

  void set(const srf_engine::msgs::DiagnosticArray& array, Clock::time_point now) {
    array_ = array;
    at_ = now;
  }
  [[nodiscard]] bool fresh(Clock::time_point now) const override { return array_ && now - at_ < kFresh; }
  [[nodiscard]] std::vector<DiagnosticsRow> rows(const std::string& app, Clock::time_point now) const override;
  [[nodiscard]] std::string label() const override { return "agg"; }

 private:
  std::optional<srf_engine::msgs::DiagnosticArray> array_;
  Clock::time_point at_{};
};

}  // namespace srf_viz::core
