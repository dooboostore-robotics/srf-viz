#pragma once
// StateStore: viz 가 구독하는 모든 값의 보관소 (Repository). 같은 토픽은 한 번만 구독하고 같은 TopicSlot 을 나눠 준다 (Flyweight).
// 화면 · 모델은 여기만 읽는다 — 플러그인이 노드를 만들어 따로 구독하지 않는다.
//   auto& map = app.store().topic<msgs::OccupancyGrid>("map", srf_engine::QOS_LATCHED);
//   if (auto grid = map.latest()) draw(*grid);
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "srf_engine/context.hpp"
#include "srf_engine/node.hpp"
#include "srf_engine/qos.hpp"
#include "srf_viz/core/connection.hpp"
#include "srf_viz/core/dispatcher.hpp"
#include "srf_viz/core/reception.hpp"
#include "srf_viz/core/robots.hpp"
#include "srf_viz/core/topic_slot.hpp"

namespace srf_viz::core {

class Store {
 public:
  Store(srf_engine::Context& context, Dispatcher& dispatcher, Robots& apps, const std::string& node_name = "viz");
  ~Store();
  Store(const Store&) = delete;
  Store& operator=(const Store&) = delete;

  // 처음 부를 때 구독한다. 같은 이름을 다른 타입으로 부르면 std::logic_error (설계 실수)
  template <class T>
  TopicSlot<T>& topic(const std::string& name, srf_engine::QoS qos = srf_engine::QOS_DEFAULT) {
    if (auto found = slots_.find(name); found != slots_.end()) {
      auto* slot = dynamic_cast<TopicSlot<T>*>(found->second.get());
      if (slot == nullptr) {
        throw std::logic_error("Store: topic '" + name + "' is " + found->second->type() + ", not " +
                               std::string(srf_engine::msgs::message_type_name<T>()));
      }
      return *slot;
    }
    auto slot = std::make_shared<TopicSlot<T>>(name, dispatcher_, apps_);
    // 콜백은 약한 참조로: 도는 중인 콜백이 슬롯을 붙들어, Store 가 사라지는 중에도 지워진 슬롯을 만지지 않는다
    std::weak_ptr<TopicSlot<T>> weak = slot;
    Robots& apps = apps_;  // Robots 는 Store 보다 오래 산다 (App 이 먼저 만든다)
    slot->keep(node_.subscribe<T>(
        name,
        [weak, &apps](const T& message) {
          const auto live = weak.lock();
          if (!live) return;
          const std::string origin = srf_engine::net::message_origin().name;
          apps.seen(origin);
          live->accept(origin, message);
        },
        qos, srf_engine::CallbackGroup::Reentrant));
    TopicSlot<T>& ref = *slot;
    slots_.emplace(name, std::move(slot));
    return ref;
  }

  // 구독 중인 토픽들 (이름순) — 토픽 화면
  [[nodiscard]] std::vector<const SlotBase*> slots() const;
  [[nodiscard]] const SlotBase* find(const std::string& name) const;

  [[nodiscard]] srf_engine::Context& context() { return context_; }
  [[nodiscard]] srf_engine::Node& node() { return node_; }
  [[nodiscard]] Robots& robots() { return apps_; }
  [[nodiscard]] Reception& reception() { return reception_; }
  [[nodiscard]] Dispatcher& dispatcher() { return dispatcher_; }

 private:
  srf_engine::Context& context_;
  Dispatcher& dispatcher_;
  Robots& apps_;
  srf_engine::Node node_;
  Reception reception_;  // 대상 (Robots::targets) 의 것만 받는다
  Connection targets_changed_;
  std::map<std::string, std::shared_ptr<SlotBase>> slots_;  // 화면 스레드에서만 더한다
};

}  // namespace srf_viz::core
