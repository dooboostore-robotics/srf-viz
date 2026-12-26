#pragma once
// 진단 모델 (화면 셋 공용 · ViewModel): diagnostics · diagnostics_agg · diagnostics_toplevel_state 를 보낸 로봇(App)별로 모은다.
// 노드마다 따로 내는 배열을 놓치지 않게 TopicInbox 로 받고, 화면 스레드에서 AppDiagnostics 에 넣는다.
// 보는 로봇이 있으면 그 로봇 + 이 App 것만, 없으면 모두 (로봇별 묶음). 상태바 진단 칸은 summary() 를 쓴다.
#include <chrono>
#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "srf_engine/msgs.hpp"
#include "srf_viz/core/models/diagnostics/app_diagnostics.hpp"
#include "srf_viz/core/signal.hpp"
#include "srf_viz/core/topic_inbox.hpp"

namespace srf_viz::core {

class Store;
class Robots;

// 로봇 하나 몫 (화면에 그릴 값)
struct DiagnosticsGroup {
  std::string app;  // "" = 이 App
  std::string label;  // Robots::label
  std::string source;  // "agg" · "직접 모음"
  std::optional<int> toplevel;
  std::vector<DiagnosticsRow> rows;
};

// 보이는 항목 수 (agg 그룹 요약 줄은 빼고)
struct DiagnosticsSummary {
  std::size_t total = 0;
  std::size_t warn = 0;
  std::size_t error = 0;  // ERROR · STALE
};

class DiagnosticsModel {
 public:
  using Clock = std::chrono::steady_clock;

  DiagnosticsModel(Store& store, Robots& apps);
  DiagnosticsModel(const DiagnosticsModel&) = delete;
  DiagnosticsModel& operator=(const DiagnosticsModel&) = delete;

  // 화면 스레드에서. 로봇 이름순 ("" = 이 App 이 맨 앞), 진단이 없는 로봇은 빠진다
  [[nodiscard]] std::vector<DiagnosticsGroup> groups(Clock::time_point now = Clock::now()) const;
  [[nodiscard]] DiagnosticsSummary summary(Clock::time_point now = Clock::now()) const;

  // 새 진단이 왔다 · 보는 로봇이 바뀌었다 (화면 스레드)
  Signal<> changed;

 private:
  void collect();
  [[nodiscard]] bool shown(const std::string& app) const;

  Robots& apps_;
  TopicInbox<srf_engine::msgs::DiagnosticArray> raw_;
  TopicInbox<srf_engine::msgs::DiagnosticArray> aggregated_;
  TopicInbox<srf_engine::msgs::DiagnosticStatus> toplevel_;
  std::map<std::string, AppDiagnostics> by_app_;
  Connection raw_changed_;
  Connection aggregated_changed_;
  Connection toplevel_changed_;
  Connection apps_changed_;
};

}  // namespace srf_viz::core
