#pragma once
// 헤더에서 고른 App 들이 내는 토픽 목록 (App 마다 한 묶음, 둘이 같은 토픽을 내면 저마다 한 줄) · 형식 이름. 붙은 App 이 없으면 이 App 안의 것.
//   kPeriod 마다 · 고름이 바뀌면 바로 다시 본다. App 이 무엇을 내는지는 AppTopics 가 묻는다.
#include <chrono>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "srf_engine/topic/subscription_stats.hpp"
#include "srf_viz/core/models/topics/app_topics.hpp"
#include "srf_viz/core/signal.hpp"

namespace srf_engine {
class Context;
}

namespace srf_viz::core {

class Robots;

struct TopicEntry {
  std::string app;      // 내는 App 의 이름 ("" = App 을 고르지 않았다)
  std::string name;
  std::string type;     // "sensor_msgs/LaserScan" · 모르면 ""
  bool remote = false;  // peer 가 알린 토픽
  friend bool operator==(const TopicEntry&, const TopicEntry&) = default;
};

class TopicCatalog {
 public:
  using Clock = std::chrono::steady_clock;
  static constexpr std::chrono::seconds kPeriod{2};

  TopicCatalog(srf_engine::Context& context, const Robots& apps) : context_(context), apps_(apps), app_topics_(context) {}

  // 화면 스레드에서 자주. kPeriod 가 지났으면 refresh()
  void tick(Clock::time_point now = Clock::now());
  // 지금 다시 본다. 바뀌었으면 changed
  void refresh(Clock::time_point now = Clock::now());

  // App 이름순, 그 안에서 토픽 이름순
  [[nodiscard]] const std::vector<TopicEntry>& entries() const { return entries_; }
  [[nodiscard]] const TopicEntry* find(const std::string& name) const;
  // 이 viz 의 구독들이 센 것 (받음 · 버림 · 나이 · deadline). 구독하지 않는 토픽이면 nullptr
  [[nodiscard]] const srf_engine::SubscriptionStats* stats(const std::string& name) const;

  Signal<> changed;

 private:
  srf_engine::Context& context_;
  const Robots& apps_;
  std::vector<TopicEntry> entries_;
  std::map<std::string, srf_engine::SubscriptionStats> stats_;
  std::optional<Clock::time_point> refreshed_;
  std::vector<std::string> chosen_;  // 지난번에 본 고름
  std::uint64_t answers_ = 0;        // 지난번에 본 AppTopics::version
  AppTopics app_topics_;
};

}  // namespace srf_viz::core
