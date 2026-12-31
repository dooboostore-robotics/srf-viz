#pragma once

#include <chrono>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "srf_viz/core/models/topics/app_topics.hpp"
#include "srf_viz/core/store.hpp"
#include "srf_viz/qt/app_topic_rows.hpp"
#include "topic_counter.hpp"

namespace srf_viz::qt {

// The topics on the left: those of the store, those that plugins subscribed to themselves, and those that the attached Apps tell of. Each can be switched.
//   Screen thread only
class TopicTable {
 public:
  TopicTable(srf_engine::Context& context, core::Store& store);
  TopicTable(const TopicTable&) = delete;
  TopicTable& operator=(const TopicTable&) = delete;

  [[nodiscard]] std::vector<TopicRow> rows(const std::string& reference) const;  // by name, with what came from the reference ★
  [[nodiscard]] std::vector<AppTopicRows> app_rows(const std::string& reference);  // one group for each target. Call it often: it asks the Apps what they publish
  // Off: a topic of the store or a plugin is not received any more, its last value stays. On, for a topic nobody subscribed to: it is counted
  void switch_topic(const std::string& topic, bool on);
  [[nodiscard]] std::map<std::string, std::string> remote();  // topic → type, as the attached Apps told. Asks again every 2 s

 private:
  [[nodiscard]] bool counted(const std::string& topic) const { return store_.find(topic) != nullptr || counters_.count(topic) != 0; }
  void count(const std::string& topic, const std::string& type, bool from_remote);
  void follow_plugins();                                       // a counter for each topic a plugin subscribed to itself
  void fill(TopicRow& row, const std::string& app) const;  // count · hz · recent: what came from the App ("" = from anyone)

  srf_engine::Context& context_;
  core::Store& store_;
  std::map<std::string, std::unique_ptr<TopicCounter>> counters_;
  std::map<std::string, std::string> remote_;
  std::chrono::steady_clock::time_point ask_again_{};
  core::AppTopics app_topics_;
};

}  // namespace srf_viz::qt
