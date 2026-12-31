#pragma once

#include <map>
#include <memory>
#include <mutex>
#include <string>

#include "srf_engine/node.hpp"
#include "srf_viz/core/rate.hpp"

namespace srf_viz::qt {

// Counts a topic of any type that the core store does not keep, for as long as it lives
class TopicCounter {
 public:
  // nullptr when this viewer can not read the type. from_remote: a person switched it on, no panel uses it
  [[nodiscard]] static std::unique_ptr<TopicCounter> open(srf_engine::Context& context, const std::string& node, const std::string& topic, const std::string& type, bool from_remote);
  ~TopicCounter();
  TopicCounter(const TopicCounter&) = delete;
  TopicCounter& operator=(const TopicCounter&) = delete;

  [[nodiscard]] const std::string& type() const { return type_; }
  [[nodiscard]] bool from_remote() const { return from_remote_; }
  [[nodiscard]] core::Rate rate(const std::string& app) const;  // "" = of all

 private:
  TopicCounter(std::string type, bool from_remote) : type_(std::move(type)), from_remote_(from_remote) {}

  struct Heard {
    std::mutex mutex;
    core::Rate all;                          // mutex
    std::map<std::string, core::Rate> apps;  // mutex
  };
  const std::string type_;
  const bool from_remote_;
  const std::shared_ptr<Heard> heard_ = std::make_shared<Heard>();  // a callback that still runs holds it
  std::shared_ptr<srf_engine::detail::SubscriptionBase> subscription_;
};

}  // namespace srf_viz::qt
