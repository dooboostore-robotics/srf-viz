#pragma once

#include <chrono>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "srf_engine/msgs.hpp"
#include "srf_engine/node.hpp"

namespace srf_viz {

// 화면 한 줄. depth 0 = 그룹 요약 또는 묶이지 않은 항목, 1 = 그룹 안의 항목.
struct DiagnosticsRow {
  int depth = 0;
  std::string name;  // 보여 줄 이름 (그룹 안이면 그룹 접두어를 뗀 원래 이름)
  int level = 0;     // 0 OK, 1 WARN, 2 ERROR, 3 STALE
  std::string message;
  std::string hardware_id;
  std::vector<srf_engine::msgs::KeyValue> values;
};

struct DiagnosticsSnapshot {
  bool aggregated = false;  // diagnostic_aggregator 결과면 true, 아니면 diagnostics 를 직접 모은 것
  std::optional<srf_engine::msgs::DiagnosticStatus> toplevel;
  std::vector<DiagnosticsRow> rows;
};

// Qt · TUI 진단 패널이 같이 쓰는 모델.
// diagnostics_agg 가 최근(5 s 안)에 왔으면 그것을, 없으면 diagnostics 를 이름별로 직접 모아 보여 준다
// (직접 모을 때는 15 s 동안 소식이 없는 항목을 STALE 로 표시한다).
class DiagnosticsView {
 public:
  explicit DiagnosticsView(srf_engine::Node& node);

  // apps: 이 App 들의 것과 이 App 자신의 것만 (비면 모두). 대상에서 뺀 App 은 더 보내지 않는다: STALE 로 남기지 않는다
  [[nodiscard]] DiagnosticsSnapshot snapshot(const std::vector<std::string>& apps = {}) const;

 private:
  using Clock = std::chrono::steady_clock;
  struct Raw {
    srf_engine::msgs::DiagnosticStatus status;
    Clock::time_point received;
    std::string app;  // 보낸 App. 비면 이 App
  };

  mutable std::mutex mutex_;
  std::map<std::string, Raw> raw_;
  std::optional<srf_engine::msgs::DiagnosticArray> aggregated_;
  Clock::time_point aggregated_at_{};
  std::optional<srf_engine::msgs::DiagnosticStatus> toplevel_;
  Clock::time_point toplevel_at_{};
  srf_engine::Subscription<srf_engine::msgs::DiagnosticArray> raw_subscription_;
  srf_engine::Subscription<srf_engine::msgs::DiagnosticArray> aggregated_subscription_;
  srf_engine::Subscription<srf_engine::msgs::DiagnosticStatus> toplevel_subscription_;
};

// "OK" · "WARN" · "ERROR" · "STALE"
[[nodiscard]] const char* diagnostic_level_name(int level);

}  // namespace srf_viz
