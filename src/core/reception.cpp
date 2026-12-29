#include "srf_viz/core/reception.hpp"

#include <utility>

#include "srf_engine/context.hpp"
#include "srf_engine/net/app_filter.hpp"

namespace srf_viz::core {

void Reception::pick(const std::vector<std::string>& apps) {
  std::set<std::string> next(apps.begin(), apps.end());
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (picked_ == next) return;
    picked_ = std::move(next);
  }
  apply();
}

void Reception::from_all(const std::string& topic) {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!all_.insert(topic).second) return;
  }
  apply();
}

void Reception::mute(const std::string& topic, bool muted) {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (muted ? !off_.insert(topic).second : off_.erase(topic) == 0) return;
  }
  apply();
}

void Reception::mute(const std::string& topic, const std::string& app, bool muted) {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    auto& apps = muted_[topic];
    const bool changed = muted ? apps.insert(app).second : apps.erase(app) != 0;
    if (apps.empty()) muted_.erase(topic);
    if (!changed) return;
  }
  apply();
}

bool Reception::muted(const std::string& topic, const std::string& app) const {
  std::lock_guard<std::mutex> lock(mutex_);
  if (off_.count(topic) != 0) return true;
  const auto found = muted_.find(topic);
  return found != muted_.end() && found->second.count(app) != 0;
}

std::vector<std::string> Reception::muted_apps(const std::string& topic) const {
  std::lock_guard<std::mutex> lock(mutex_);
  const auto found = muted_.find(topic);
  return found == muted_.end() ? std::vector<std::string>{} : std::vector<std::string>(found->second.begin(), found->second.end());
}

void Reception::apply() {
  namespace net = srf_engine::net;
  std::lock_guard<std::mutex> turn(apply_mutex_);
  std::vector<std::string> picked;
  std::map<std::string, net::AppFilter> topics;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    picked = {picked_.begin(), picked_.end()};
    for (const auto& [topic, apps] : muted_) {
      if (picked_.empty()) break;  // "그 App 말고 모두" 는 적을 수 없다: 받아서 버린다 (muted)
      std::vector<std::string> left;
      for (const auto& app : picked)
        if (apps.count(app) == 0) left.push_back(app);
      topics.insert_or_assign(topic, left.empty() ? net::no_app() : net::apps_named(left));
    }
    for (const auto& topic : all_) topics.insert_or_assign(topic, net::AppFilter{});
    for (const auto& topic : off_) topics.insert_or_assign(topic, net::no_app());
  }
  context_.topics().receive_from(node_, net::apps_named(picked), std::move(topics));
}

}  // namespace srf_viz::core
