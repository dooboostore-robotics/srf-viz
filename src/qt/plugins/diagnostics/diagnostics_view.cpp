#include "diagnostics_view.hpp"

#include <algorithm>

#include "srf_engine/net/message_origin.hpp"

namespace srf_viz {

namespace {

constexpr auto kAggregatedFresh = std::chrono::seconds(5);
constexpr auto kRawStale = std::chrono::seconds(15);

DiagnosticsRow row_of(const srf_engine::msgs::DiagnosticStatus& status, int depth, std::string name) {
  return DiagnosticsRow{depth, std::move(name), status.level, status.message, status.hardware_id, status.values};
}

}  // namespace

const char* diagnostic_level_name(int level) {
  switch (level) {
    case 0:
      return "OK";
    case 1:
      return "WARN";
    case 2:
      return "ERROR";
    default:
      return "STALE";
  }
}

DiagnosticsView::DiagnosticsView(srf_engine::Node& node) {
  raw_subscription_ = node.subscribe<srf_engine::msgs::DiagnosticArray>(
      srf_engine::DIAGNOSTICS_TOPIC_NAME, [this](const srf_engine::msgs::DiagnosticArray& array) {
        // 로봇 여럿이 같은 이름 (예: "opencr") 을 내도 섞이지 않게 보낸 App 이름을 앞에 붙인다 (웹 진단 탭과 같다)
        // shortcut: diagnostics_agg · toplevel 은 App 을 가리지 않는다 — 여러 로봇에 aggregator 를 켜면 나눈다
        const auto origin = srf_engine::net::message_origin();
        const std::string prefix = origin.remote() && !origin.name.empty() ? "[" + origin.name + "] " : "";
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& status : array.status) {
          if (status.message == srf_engine::DIAGNOSTIC_OFF) raw_.erase(prefix + status.name);  // 껐거나 노드가 끝났다: STALE 로 남기지 않는다
          else raw_[prefix + status.name] = Raw{status, Clock::now(), origin.remote() ? origin.name : std::string()};
        }
      }, srf_engine::QOS_DIAGNOSTICS);
  aggregated_subscription_ = node.subscribe<srf_engine::msgs::DiagnosticArray>(
      srf_engine::DIAGNOSTICS_AGG_TOPIC_NAME, [this](const srf_engine::msgs::DiagnosticArray& array) {
        std::lock_guard<std::mutex> lock(mutex_);
        aggregated_ = array;
        aggregated_at_ = Clock::now();
      });
  toplevel_subscription_ = node.subscribe<srf_engine::msgs::DiagnosticStatus>(
      srf_engine::DIAGNOSTICS_TOPLEVEL_STATE_TOPIC_NAME, [this](const srf_engine::msgs::DiagnosticStatus& status) {
        std::lock_guard<std::mutex> lock(mutex_);
        toplevel_ = status;
        toplevel_at_ = Clock::now();
      });
}

DiagnosticsSnapshot DiagnosticsView::snapshot(const std::vector<std::string>& apps) const {
  const auto now = Clock::now();
  std::lock_guard<std::mutex> lock(mutex_);
  DiagnosticsSnapshot snapshot;
  if (toplevel_ && now - toplevel_at_ < kAggregatedFresh) {
    snapshot.toplevel = toplevel_;
  }
  if (aggregated_ && now - aggregated_at_ < kAggregatedFresh) {
    // aggregator 순서: "/<그룹>" 요약 다음에 "/<그룹>/<이름>" 항목들
    snapshot.aggregated = true;
    std::string group;
    for (const auto& status : aggregated_->status) {
      const bool child = !group.empty() && status.name.rfind(group + "/", 0) == 0;
      if (child) {
        snapshot.rows.push_back(row_of(status, 1, status.name.substr(group.size() + 1)));
      } else {
        group = status.name;
        snapshot.rows.push_back(row_of(status, 0, status.name.empty() ? status.name : status.name.substr(1)));
      }
    }
    return snapshot;
  }
  for (const auto& [name, raw] : raw_) {
    if (!apps.empty() && !raw.app.empty() && std::find(apps.begin(), apps.end(), raw.app) == apps.end()) continue;
    DiagnosticsRow row = row_of(raw.status, 0, name);
    if (now - raw.received > kRawStale) {
      row.level = 3;
    }
    snapshot.rows.push_back(std::move(row));
  }
  return snapshot;
}

}  // namespace srf_viz
