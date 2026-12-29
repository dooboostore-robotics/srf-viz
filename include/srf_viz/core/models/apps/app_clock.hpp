#pragma once
// App 카드의 시계 한 줄 (Qt · TUI 가 같이 쓴다, 웹은 이 viz 의 srf/apps 에 실린 같은 값): 그 App 의 시계가 이 viz 의 것과 얼마나 다른가.
//   값은 이 viz App 의 PeerNetwork 가 잰다 (srf_engine::net::ClockOffset — 거쳐 닿는 App 도).
#include <cstdio>
#include <string>
#include <vector>

#include "srf_engine/context.hpp"
#include "srf_engine/net/net_peer.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::core {

struct AppClock {
  static constexpr const char* kOffReason = i18n::tr_later("srf-viz.common.the_clock_is_off_set");
  std::string text = tr("srf-viz.common.clock_unknown");  // "시계 +1.23 s (±4 ms)" · "시계 시뮬 시간" · "시계 기준 (이 viz)"
  bool off = false;                // 문턱 (PeerNetworkOptions::clock_warn_sec) 을 넘었다 → 경고색 + kOffReason

  // 이 viz 가 아는 시계들에서 App id (srf/apps 의 16 진수) 의 것
  [[nodiscard]] static AppClock find(const srf_engine::Context& context, const std::vector<srf_engine::net::ClockOffset>& clocks, const std::string& id) {
    const auto hex = [](std::uint64_t value) {
      char text[17];
      std::snprintf(text, sizeof(text), "%016llx", static_cast<unsigned long long>(value));
      return std::string(text);
    };
    if (id == hex(context.id())) return {tr("srf-viz.common.clock_reference_this_viz"), false};
    for (const auto& clock : clocks)
      if (hex(clock.id) == id) return {i18n::text("srf-viz.common.clock", clock.simulated ? tr("srf-viz.common.simulated_time") : srf_engine::net::to_string(clock).c_str()), clock.off};
    return {};
  }
  [[nodiscard]] static std::vector<srf_engine::net::ClockOffset> known(const srf_engine::Context& context) {
    const auto* network = context.peer_network();
    return network == nullptr ? std::vector<srf_engine::net::ClockOffset>{} : network->clocks();
  }
};

}  // namespace srf_viz::core
