#include "topic_table.hpp"

#include <algorithm>
#include <optional>
#include <utility>

#include "srf_engine/net/net_peer.hpp"

namespace srf_viz::qt {

TopicTable::TopicTable(srf_engine::Context& context, core::Store& store) : context_(context), store_(store), app_topics_(context) {}

void TopicTable::count(const std::string& topic, const std::string& type, bool from_remote) {
  if (auto counter = TopicCounter::open(context_, store_.node().name(), topic, type, from_remote)) counters_.emplace(topic, std::move(counter));
}

void TopicTable::switch_topic(const std::string& topic, bool on) {
  const auto counter = counters_.find(topic);
  if (!on && counter != counters_.end() && counter->second->from_remote()) {
    counters_.erase(counter);
    return;
  }
  store_.reception().mute(topic, !on);
  if (!on || counted(topic)) return;
  if (const auto type = remote_.find(topic); type != remote_.end()) count(topic, type->second, true);
}

void TopicTable::follow_plugins() {
  std::map<std::string, std::pair<std::string, int>> subscribed;  // topic → type, how many subscriptions of this node (with those of the counters)
  for (const auto& endpoint : context_.topics().endpoints())
    if (!endpoint.publisher && endpoint.node == store_.node().name()) subscribed.try_emplace(endpoint.topic, endpoint.type, 0).first->second.second++;
  std::erase_if(counters_, [&](const auto& counter) {
    if (counter.second->from_remote()) return false;
    const auto found = subscribed.find(counter.first);
    if (found != subscribed.end() && found->second.second > 1) return false;
    if (found != subscribed.end()) subscribed.erase(found);
    return true;  // only the counter is left: it must not keep the topic coming
  });
  for (const auto& [topic, entry] : subscribed)
    if (!counted(topic)) count(topic, entry.first, false);
}

std::map<std::string, std::string> TopicTable::remote() {
  auto* network = context_.peer_network();
  if (network == nullptr) return {};
  if (const auto now = std::chrono::steady_clock::now(); now >= ask_again_) {
    network->request_remote_topics();
    ask_again_ = now + std::chrono::seconds(2);
  }
  remote_ = network->remote_topics();
  return remote_;
}

void TopicTable::fill(TopicRow& row, const std::string& app) const {
  std::optional<double> age;
  if (const auto* slot = store_.find(row.topic)) {
    row.count = slot->count(app), row.hz = slot->hz(app), age = slot->age(app);
  } else {
    const auto counter = counters_.find(row.topic);
    const core::Rate rate = counter == counters_.end() ? core::Rate{} : counter->second->rate(app);
    row.count = rate.count(), row.hz = rate.hz(), age = rate.age();
  }
  row.recent = age && *age < 2.0;
}

std::vector<TopicRow> TopicTable::rows(const std::string& reference) const {
  std::map<std::string, TopicRow> rows;
  for (const auto* slot : store_.all()) rows[slot->name()] = TopicRow{.topic = slot->name(), .type = slot->type(), .latched = slot->latched()};
  for (const auto& [topic, counter] : counters_) rows.try_emplace(topic, TopicRow{.topic = topic, .type = counter->type(), .core = !counter->from_remote()});
  for (auto& [topic, row] : rows) {
    fill(row, reference);
    row.subscribed = !store_.reception().muted(topic);
  }
  for (const auto& info : context_.topics().topic_info())
    if (const auto row = rows.find(info.topic); row != rows.end()) row->second.stats = info.stats;
  for (const auto& [topic, type] : remote_) rows.try_emplace(topic, TopicRow{.topic = topic, .type = type, .subscribed = false, .core = false});
  std::vector<TopicRow> out;
  for (auto& [topic, row] : rows) out.push_back(std::move(row));
  return out;
}

std::vector<AppTopicRows> TopicTable::app_rows(const std::string& reference) {
  const auto apps = store_.robots().targets();
  app_topics_.tick(apps);
  follow_plugins();
  const auto all = rows(reference);
  if (apps.empty()) return {{"", all}};
  core::AppTopics::Topics types;
  for (const auto& row : all) types.emplace(row.topic, row.type);
  std::vector<AppTopicRows> out;
  for (const auto& app : apps) {
    AppTopicRows group{app, {}};
    for (const auto& [topic, type] : app_topics_.of(app, types)) {
      const auto known = std::find_if(all.begin(), all.end(), [&name = topic](const auto& row) { return row.topic == name; });
      TopicRow row = known == all.end() ? TopicRow{.topic = topic, .type = type, .subscribed = false, .core = false} : *known;
      fill(row, app);
      group.rows.push_back(std::move(row));
    }
    out.push_back(std::move(group));
  }
  return out;
}

}  // namespace srf_viz::qt
