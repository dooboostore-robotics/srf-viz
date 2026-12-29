#include "srf_viz/core/models/topics/topic_catalog.hpp"

#include <map>

#include "srf_engine/context.hpp"
#include "srf_engine/net/net_peer.hpp"
#include "srf_viz/core/robots.hpp"

namespace srf_viz::core {

void TopicCatalog::tick(Clock::time_point now) {
  auto chosen = apps_.targets();
  app_topics_.tick(chosen, now);
  if (!refreshed_ || now - *refreshed_ >= kPeriod || chosen != chosen_ || app_topics_.version() != answers_) refresh(now);
}

void TopicCatalog::refresh(Clock::time_point now) {
  refreshed_ = now;
  chosen_ = apps_.targets();
  answers_ = app_topics_.version();
  std::map<std::string, TopicEntry> found;
  // 이 App 안: 한 번이라도 발행된 것만 (구독만 걸린 빈 통로는 토픽이 아니다)
  stats_.clear();
  for (const auto& info : context_.topics().topic_info()) {
    if (info.subscribers > 0) stats_[info.topic] = info.stats;
    if (info.messages > 0) found[info.topic] = {"", info.topic, info.type, false};
  }
  if (auto* network = context_.peer_network(); network != nullptr) {
    for (const auto& [name, type] : network->remote_topics()) {
      TopicEntry& entry = found[name];
      entry.name = name;
      if (entry.type.empty()) entry.type = type;
      entry.remote = true;
    }
    network->request_remote_topics();  // 답은 다음 refresh 에서 보인다
  }
  std::vector<TopicEntry> next;
  if (chosen_.empty()) {
    for (auto& [name, entry] : found) next.push_back(std::move(entry));
  } else {
    AppTopics::Topics all;
    for (const auto& [name, entry] : found) all.emplace(name, entry.type);
    for (const auto& app : chosen_)
      for (const auto& [name, type] : app_topics_.of(app, all)) next.push_back({app, name, type, true});
  }
  if (next == entries_) return;
  entries_ = std::move(next);
  changed.emit();
}

const srf_engine::SubscriptionStats* TopicCatalog::stats(const std::string& name) const {
  const auto found = stats_.find(name);
  return found == stats_.end() ? nullptr : &found->second;
}

const TopicEntry* TopicCatalog::find(const std::string& name) const {
  for (const auto& entry : entries_) {
    if (entry.name == name) return &entry;
  }
  return nullptr;
}

}  // namespace srf_viz::core
