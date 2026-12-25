#include "srf_viz/tui/bars/state/connection_state.hpp"

#include <algorithm>
#include <cstdio>
#include <optional>

#include "srf_engine/context.hpp"
#include "srf_engine/net/net_peer.hpp"
#include "srf_viz/core/store.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::tui {

namespace {
constexpr std::size_t kWave = 8;

std::string per_second(double rate) {
  char text[32];
  std::snprintf(text, sizeof(text), "%.0f msg/s", rate);
  return text;
}
}  // namespace

bool ConnectionState::connected() const {
  const auto* network = context_.peer_network();
  return network != nullptr && !network->peers().empty();
}

ConnectionState::Flowing ConnectionState::flowing() const {
  double rate = 0.0;
  std::optional<double> age;
  for (const auto* slot : store_.slots()) {
    rate += slot->hz();
    if (const auto a = slot->age()) age = std::min(age.value_or(*a), *a);
  }
  rates_.sample(rate);
  return {core::pulse(age), rates_.values().back()};
}

std::string ConnectionState::text() const {
  if (context_.peer_network() == nullptr) return std::string("● ") + tr("srf-viz.connection_state.local");
  if (!connected()) {
    rates_ = {};  // 다시 붙으면 새로 — 끊긴 앞뒤가 이어져 보이지 않게
    return std::string("○ ") + tr("srf-viz.connection_state.not_connected");
  }
  const Flowing now = flowing();
  return now.mark + " " + tr("srf-viz.common.connected") + " " + core::spark(rates_.values(), kWave) + " " + per_second(now.rate);
}

core::Tone ConnectionState::tone() const {
  if (context_.peer_network() == nullptr) return core::Tone::Info;
  return connected() ? core::Tone::Good : core::Tone::Error;
}

Lines ConnectionState::summary() const {
  if (!connected()) return State::summary();
  const Flowing now = flowing();
  return {{.text = now.mark + " " + tr("srf-viz.common.connected"), .figure = core::Wave{rates_.values()}, .value = per_second(now.rate)}};
}

}  // namespace srf_viz::tui
