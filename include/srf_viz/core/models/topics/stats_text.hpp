#pragma once
// 토픽 목록의 좁은 칸에 넣는 한 줄 (웹 · Qt): 이 viz 의 구독이 센 것. 전체 글은 srf_engine::to_string(SubscriptionStats).
#include <cstdio>
#include <string>

#include "srf_engine/topic/subscription_stats.hpp"
#include "srf_engine/util/i18n/text.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::core {

// "버림 3 · 12ms · 어김 1 · 받음 120" (어김 = deadline, 있을 때만 — 좁아서 잘려도 앞의 것이 보이게). 아직 아무것도 없으면 ""
[[nodiscard]] inline std::string short_stats(const srf_engine::SubscriptionStats& stats) {
  if (stats.received == 0 && !stats.attention()) return {};
  std::string out = stats.incompatible > 0 ? std::string(tr("srf-viz.stats_text.deadline_mismatch")) + " · " : std::string();
  out += i18n::text("srf-viz.stats_text.dropped", static_cast<unsigned long long>(stats.dropped + stats.expired));
  char age[24] = " · ?";  // 시계 차이를 모르는 App 의 것
  if (stats.age >= 0.0) std::snprintf(age, sizeof(age), stats.age < 1.0 ? " · %.0fms" : " · %.1fs", stats.age < 1.0 ? stats.age * 1e3 : stats.age);
  out += age;
  if (stats.deadline > 0.0) out += " · " + i18n::text("srf-viz.stats_text.missed", static_cast<unsigned long long>(stats.deadline_missed));
  return out + " · " + i18n::text("srf-viz.stats_text.received", static_cast<unsigned long long>(stats.received));
}

}  // namespace srf_viz::core
