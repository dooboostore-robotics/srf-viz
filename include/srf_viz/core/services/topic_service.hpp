#pragma once
// 토픽: 듣고, 낸다. 듣는 값은 Store 가 들고 있다 (토픽마다 한 번 구독, App 마다 마지막 값). 화면 스레드에서
//   auto& map = topics.subscribe<msgs::OccupancyGrid>("map", srf_engine::QOS_LATCHED);
//   topics.publish("initialpose", pose, srf_engine::QOS_DEFAULT);
// 몰기 (cmd_vel_teleop) 는 DriveChannel: 대상에서 빠지는 로봇을 세운다
#include <optional>
#include <string>

#include "srf_engine/net/app_filter.hpp"
#include "srf_engine/node.hpp"
#include "srf_engine/qos.hpp"
#include "srf_viz/core/robots.hpp"
#include "srf_viz/core/store.hpp"
#include "srf_viz/core/topic_slot.hpp"

namespace srf_viz::core {

class TopicService {
 public:
  explicit TopicService(Store& store, const std::string& node_name = "viz_bus") : store_(store), node_(store.context(), node_name) {}
  TopicService(const TopicService&) = delete;
  TopicService& operator=(const TopicService&) = delete;

  template <class T>
  TopicSlot<T>& subscribe(const std::string& name, srf_engine::QoS qos = srf_engine::QOS_DEFAULT) {
    return store_.topic<T>(name, qos);
  }

  // 기준 ★ 에게 (App 이 하나도 없으면 모두). app 을 적으면 그 App 에게
  template <class T>
  void publish(const std::string& topic, const T& message, srf_engine::QoS qos = srf_engine::QOS_COMMAND, const std::optional<srf_engine::net::AppFilter>& app = std::nullopt) {
    send(topic, message, qos, app.value_or(robots().target()));
  }
  // 대상 모두에게
  template <class T>
  void publish_to_targets(const std::string& topic, const T& message, srf_engine::QoS qos = srf_engine::QOS_COMMAND) {
    send(topic, message, qos, srf_engine::net::apps_named(robots().targets()));
  }

  [[nodiscard]] Robots& robots() { return store_.robots(); }
  [[nodiscard]] Dispatcher& dispatcher() { return store_.dispatcher(); }
  [[nodiscard]] srf_engine::Node& node() { return node_; }  // DriveChannel 이 여기로 낸다

 private:
  template <class T>
  void send(const std::string& topic, const T& message, srf_engine::QoS qos, const srf_engine::net::AppFilter& to) {
    robots().commanded();
    if (to.any()) node_.publish(topic, message, qos);
    else node_.publish(topic, message, qos, to);
  }

  Store& store_;
  srf_engine::Node node_;
};

}  // namespace srf_viz::core
