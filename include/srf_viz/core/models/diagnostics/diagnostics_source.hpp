#pragma once
// 진단 줄을 내는 방식 (Strategy 의 부모): aggregator 결과 (AggregatedDiagnostics) · 직접 모음 (RawDiagnostics).
// RobotDiagnostics 가 지금 신선한 쪽을 고른다.
#include <chrono>
#include <string>
#include <vector>

#include "srf_viz/core/models/diagnostics/diagnostics_row.hpp"

namespace srf_viz::core {

class DiagnosticsSource {
 public:
  using Clock = std::chrono::steady_clock;
  virtual ~DiagnosticsSource() = default;
  // 지금 쓸 만한 값이 있나
  [[nodiscard]] virtual bool fresh(Clock::time_point now) const = 0;
  [[nodiscard]] virtual std::vector<DiagnosticsRow> rows(const std::string& app, Clock::time_point now) const = 0;
  // "agg" · "직접 모음"
  [[nodiscard]] virtual std::string label() const = 0;
};

}  // namespace srf_viz::core
