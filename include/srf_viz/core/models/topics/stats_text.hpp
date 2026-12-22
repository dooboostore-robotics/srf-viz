#pragma once
// 토픽 목록의 좁은 칸에 넣는 한 줄 (웹 · Qt): 이 viz 의 구독이 센 것. 전체 글은 srf_engine::to_string(SubscriptionStats).
#include <cstdio>
#include <string>

#include "srf_engine/topic.hpp"

namespace srf_viz::core {

// "버림 3 · 12ms · 어김 1 · 받음 120" (어김 = deadline, 있을 때만 — 좁아서 잘려도 앞의 것이 보이게). 아직 아무것도 없으면 ""
[[nodiscard]] inline std::string short_stats(const srf_engine::SubscriptionStats& stats) {
  if (stats.received == 0 && !stats.attention()) return {};
  std::string out = stats.incompatible > 0 ? "deadline 안 맞음 · " : "";
  out += "버림 " + std::to_string(stats.dropped + stats.expired);
  char age[24] = " · 나이 ?";  // 시계 차이를 모르는 App 의 것
  if (stats.age >= 0.0) std::snprintf(age, sizeof(age), stats.age < 1.0 ? " · %.0fms" : " · %.1fs", stats.age < 1.0 ? stats.age * 1e3 : stats.age);
  out += age;
  if (stats.deadline > 0.0) out += " · 어김 " + std::to_string(stats.deadline_missed);
  return out + " · 받음 " + std::to_string(stats.received);
}

}  // namespace srf_viz::core
