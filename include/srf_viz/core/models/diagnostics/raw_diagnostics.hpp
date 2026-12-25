#pragma once
// diagnostics 를 이름별로 직접 모은 것 (Strategy). 노드마다 따로 낸 배열을 합치고, kStale 넘게 소식 없는 항목은 STALE.
#include <chrono>
#include <map>
#include <string>
#include <vector>

#include "srf_engine/msgs.hpp"
#include "srf_viz/core/models/diagnostics/diagnostics_source.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::core {

class RawDiagnostics final : public DiagnosticsSource {
 public:
  static constexpr std::chrono::seconds kStale{15};

  void add(const srf_engine::msgs::DiagnosticArray& array, Clock::time_point now);
  [[nodiscard]] bool fresh(Clock::time_point) const override { return !statuses_.empty(); }
  [[nodiscard]] std::vector<DiagnosticsRow> rows(const std::string& robot, Clock::time_point now) const override;
  [[nodiscard]] std::string label() const override { return tr("srf-viz.common.collected_here"); }

 private:
  struct Heard {
    srf_engine::msgs::DiagnosticStatus status;
    Clock::time_point at;
  };
  std::map<std::string, Heard> statuses_;  // 이름순
};

}  // namespace srf_viz::core
