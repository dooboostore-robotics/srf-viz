#include "srf_viz/tui/bars/state/topic_rate_state.hpp"

#include <cstdio>

#include "srf_viz/core/topic_slot.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::tui {

std::string TopicRateState::text() const {
  char buffer[96];
  const auto age = slot_.age();
  if (!age) return label_ + " ✗";
  if (*age > kStaleSec) {
    std::snprintf(buffer, sizeof(buffer), tr("%s silent %.0f s"), label_.c_str(), *age);
    return buffer;
  }
  std::snprintf(buffer, sizeof(buffer), "%s %.0fHz", label_.c_str(), slot_.hz());
  return buffer;
}

core::Tone TopicRateState::tone() const {
  const auto age = slot_.age();
  if (!age || *age > kStaleSec) return core::Tone::Error;
  return slot_.hz() < low_ ? core::Tone::Warn : core::Tone::Good;
}

}  // namespace srf_viz::tui
