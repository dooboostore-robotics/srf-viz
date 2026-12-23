#pragma once
// 토픽 하나의 발행자 · 구독자 (ros2 topic info -v 와 같은 내용): App · 노드 · 클래스 · 진짜 QoS · 그 App 이 센 받음 · 버림.
// 세 화면이 같은 글을 쓴다. 고른 때와 열려 있는 동안 kRefresh 마다 닿는 App 들에게 묻는다 (srf_engine::net::topic_detail).
#include <chrono>
#include <string>
#include <vector>

#include "srf_engine/net/topic_detail.hpp"
#include "srf_engine/util/json.hpp"

namespace srf_viz::core {

struct TopicDetail {
  static constexpr std::chrono::seconds kRefresh{5};

  // 발행자 · 구독 하나. 모르는 값은 "?", 정하지 않은 시간 제한은 "없음"
  struct Endpoint {
    std::string app;         // "pak#aaaaaa"
    std::string node;        // "twist_mux" (노드를 거치지 않은 것은 "?")
    std::string node_class;  // "srf_mux::TwistMuxNode"
    std::string qos;         // "depth 1 · volatile · lifespan 0.3 s · deadline 없음"
    std::string stats;       // "받음 120 · 버림 3 (큐 넘침 1 · 늦음 2) · 나이 12 ms · deadline 어김 0 · 안 맞음 0" (발행자는 "")
    bool attention = false;  // 늦어 버렸거나 deadline 을 어기고 있거나 맞지 않는다
  };

  std::string topic;
  std::string type;  // 모르면 "?"
  std::vector<Endpoint> publishers, subscriptions;
  std::vector<std::string> unknown;  // 답하지 않은 App — 그 App 에 무엇이 있는지 모른다

  // 막힌다 (App 마다 서비스 호출): 작업 스레드에서
  [[nodiscard]] static TopicDetail ask(srf_engine::Context& context, const std::string& topic);
  [[nodiscard]] static TopicDetail from(const srf_engine::net::TopicDetail& detail);
  [[nodiscard]] srf_engine::Json json() const;  // 웹
};

}  // namespace srf_viz::core
