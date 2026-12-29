#pragma once
// 그래프에 있는 토픽 목록 (이 App 에서 낸 것 + 붙은 peer 들이 알린 것) · 형식 이름. kPeriod 마다 다시 보고 peer 에게도 다시 묻는다.
#include <chrono>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "srf_engine/topic/subscription_stats.hpp"
#include "srf_viz/core/signal.hpp"

namespace srf_engine {
class Context;
}

namespace srf_viz::core {

struct TopicEntry {
  std::string name;
  std::string type;     // "sensor_msgs/LaserScan" · 모르면 ""
  bool remote = false;  // peer 가 알린 토픽
  friend bool operator==(const TopicEntry&, const TopicEntry&) = default;
};

class TopicCatalog {
 public:
  using Clock = std::chrono::steady_clock;
  static constexpr std::chrono::seconds kPeriod{2};

  explicit TopicCatalog(srf_engine::Context& context) : context_(context) {}

  // 화면 스레드에서 자주. kPeriod 가 지났으면 refresh()
  void tick(Clock::time_point now = Clock::now());
  // 지금 다시 본다. 바뀌었으면 changed
  void refresh(Clock::time_point now = Clock::now());

  // 이름순
  [[nodiscard]] const std::vector<TopicEntry>& entries() const { return entries_; }
  [[nodiscard]] const TopicEntry* find(const std::string& name) const;
  // 이 viz 의 구독들이 센 것 (받음 · 버림 · 나이 · deadline). 구독하지 않는 토픽이면 nullptr
  [[nodiscard]] const srf_engine::SubscriptionStats* stats(const std::string& name) const;

  Signal<> changed;

 private:
  srf_engine::Context& context_;
  std::vector<TopicEntry> entries_;
  std::map<std::string, srf_engine::SubscriptionStats> stats_;
  std::optional<Clock::time_point> refreshed_;
};

}  // namespace srf_viz::core
