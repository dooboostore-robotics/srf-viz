#include "srf_viz/core/models/topics/app_topics.hpp"

#include <utility>

#include "srf_engine/context.hpp"
#include "srf_engine/net/origin_state.hpp"
#include "srf_viz/core/models/topics/topic_choice.hpp"

namespace srf_viz::core {

void AppTopics::tick(const std::vector<std::string>& apps, Clock::time_point now) {
  std::lock_guard<std::mutex> lock(mutex_);
  for (const auto& app : apps) {
    auto& known = known_[app];
    if (known.asking || now < known.next) continue;
    if (known.first == Clock::time_point{}) known.first = now;
    known.asking = true;
    worker_.submit([this, app] { ask(app); });
  }
}

void AppTopics::ask(const std::string& app) {
  Topics found;
  srf_engine::net::detail::call_stop() = &closing_;  // 이 스레드는 worker_ 의 것이다
  const auto told = app_infos(context_, app);
  for (const auto& info : told.infos)
    for (const auto& endpoint : info["endpoints"].as_array())
      if (endpoint["publisher"].as_bool()) found.emplace(endpoint["topic"].as_string(), endpoint["type"].as_string());
  std::lock_guard<std::mutex> lock(mutex_);
  auto& known = known_[app];
  const auto now = Clock::now();
  known.asking = false;
  known.next = now + kPeriod;
  if (told.complete) known.topics = std::move(found), known.answered = true;
  else if (!told.asked && context_.peer_network() != nullptr && now - known.first < kPeriod) known.next = now + kRetry;
  else known.failed = true;  // 전에 답했으면 그때 것을 그대로 둔다
  ++version_;
}

AppTopics::Topics AppTopics::of(const std::string& app, const Topics& all) const {
  std::lock_guard<std::mutex> lock(mutex_);
  const auto found = known_.find(app);
  if (found == known_.end()) return {};
  return found->second.failed && !found->second.answered ? all : found->second.topics;
}

}  // namespace srf_viz::core
