#include "srf_viz/core/models/topics/topics_model.hpp"

#include <set>

#include "srf_viz/core/store.hpp"

namespace srf_viz::core {

TopicsModel::TopicsModel(Store& store) : store_(store), catalog_(store.context(), store.robots()) { catalog_.refresh(); }

TopicsModel::~TopicsModel() {
  if (probe_) probe_->stop();  // 사라지는 중에는 changed 를 내지 않는다
  for (auto& [name, probe] : subscribed_) probe->stop();
}

bool TopicsModel::toggle_subscribed(const std::string& name) {
  if (const auto found = subscribed_.find(name); found != subscribed_.end()) {
    found->second->stop();
    subscribed_.erase(found);
    if (!hz(name)) std::erase_if(trails_, [&name](const auto& entry) { return entry.first.first == name; });  // 더 안 받는다 — 물결도 바로 걷는다
    return false;
  }
  const TopicEntry* entry = catalog_.find(name);
  if (entry == nullptr) return false;
  subscribed_.emplace(name, TopicProbe::open(store_.context(), store_.dispatcher(), store_.robots(), entry->name, entry->type, store_.reception().node()));
  return true;
}

void TopicsModel::tick(Trail::Clock::time_point now) {
  catalog_.tick();
  if (sampled_ && now - *sampled_ < Trail::kEvery) return;
  sampled_ = now;
  std::erase_if(trails_, [this](const auto& entry) { return catalog_.find(entry.first.first) == nullptr; });  // 사라진 토픽
  std::set<std::pair<std::string, std::string>> shown;  // 목록의 줄 + 고른 토픽을 보낸 App 마다
  for (const auto& entry : catalog_.entries()) shown.insert({entry.name, entry.app});
  if (probe_)
    for (const auto& app : probe_->robots()) shown.insert({probe_->name(), app});
  for (const auto& key : shown) {
    if (const auto rate = hz(key.first, key.second)) trails_[key].push(*rate);
    else trails_.erase(key);
  }
}

const std::vector<double>& TopicsModel::trail(const std::string& name, const std::string& app) const {
  static const std::vector<double> kNone;
  const auto found = trails_.find({name, app});
  return found == trails_.end() ? kNone : found->second.values();
}

std::optional<double> TopicsModel::hz(const std::string& name, const std::string& app) const {
  if (const auto found = subscribed_.find(name); found != subscribed_.end()) return found->second->hz(app);
  if (probe_ && probe_->name() == name) return probe_->hz(app);
  if (const SlotBase* slot = store_.find(name)) return slot->hz(app);
  return std::nullopt;
}

void TopicsModel::watch(const std::string& name) {
  if (name == watching()) return;
  const TopicEntry* entry = catalog_.find(name);
  if (entry == nullptr) return;
  unwatch();
  probe_ = TopicProbe::open(store_.context(), store_.dispatcher(), store_.robots(), entry->name, entry->type, store_.reception().node());
  probe_changed_ = probe_->changed.connect([this] { changed.fire(); });
  changed.fire();
}

void TopicsModel::unwatch() {
  if (!probe_) return;
  probe_changed_.disconnect();
  probe_->stop();
  std::erase_if(trails_, [this](const auto& entry) { return entry.first.first == probe_->name() && !entry.first.second.empty(); });
  probe_.reset();
  changed.fire();
}

}  // namespace srf_viz::core
