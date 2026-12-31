#pragma once

#include <cstdint>
#include <string>

#include "srf_engine/topic/topic_registry.hpp"

namespace srf_viz::qt {

// One line of the table of topics. count · hz · recent are of one App: that of the group, else the reference ★
struct TopicRow {
  std::string topic;
  std::string type;
  std::uint64_t count = 0;
  double hz = 0.0;  // of the last 2 s
  bool recent = false;
  bool subscribed = true;  // received by this viewer
  bool core = true;        // received by itself. Else a topic that an attached App told of: switched on, it is only counted
  bool latched = false;
  srf_engine::SubscriptionStats stats{};  // of the subscriptions of this viewer
};

}  // namespace srf_viz::qt
