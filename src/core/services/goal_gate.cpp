#include "srf_viz/core/services/goal_gate.hpp"

#include <algorithm>

namespace srf_viz::core {

namespace {
const std::string kAll = srf_engine::net::to_string(srf_engine::net::AppFilter{});
}  // namespace

GoalGate::Ticket GoalGate::enter(const std::string& action, const srf_engine::net::AppFilter& to) const {
  std::lock_guard<std::mutex> lock(mutex_);
  return {cancels_, action, srf_engine::net::to_string(to)};
}

void GoalGate::cancel(const std::vector<std::string>& actions, const std::vector<srf_engine::net::AppFilter>& targets) {
  std::lock_guard<std::mutex> lock(mutex_);
  ++cancels_;
  for (const auto& action : actions)
    for (const auto& to : targets) last_[action][srf_engine::net::to_string(to)] = cancels_;
}

bool GoalGate::passed(const Ticket& ticket) const {
  std::lock_guard<std::mutex> lock(mutex_);
  return cancels_ != ticket.cancels;
}

bool GoalGate::canceled(const Ticket& ticket) const {
  std::lock_guard<std::mutex> lock(mutex_);
  const auto found = last_.find(ticket.action);
  return found != last_.end() && std::any_of(found->second.begin(), found->second.end(), [&](const auto& last) {
    return last.second > ticket.cancels && (last.first == ticket.app || last.first == kAll || ticket.app == kAll);
  });
}

}  // namespace srf_viz::core
