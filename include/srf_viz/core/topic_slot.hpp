#pragma once
// 토픽 하나의 최신 값 (로봇별) · 수신 빈도 · 판(version) · changed 신호. Store 가 만들고 나눠 준다 (Flyweight).
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "srf_engine/node.hpp"
#include "srf_viz/core/connection.hpp"
#include "srf_viz/core/dispatcher.hpp"
#include "srf_viz/core/lifetime.hpp"
#include "srf_viz/core/rate.hpp"
#include "srf_viz/core/robots.hpp"
#include "srf_viz/core/signal.hpp"
#include "srf_viz/core/slot_base.hpp"

namespace srf_viz::core {

template <class T>
class TopicSlot final : public SlotBase {
 public:
  TopicSlot(std::string name, Dispatcher& dispatcher, Robots& apps, bool latched = false)
      : SlotBase(std::move(name), std::string(srf_engine::msgs::message_type_name<T>()), dispatcher, apps, latched) {}

  // 기준 ★ 로봇의 값 (안 냈으면 없음). 기준이 없으면 (로봇 없음) 가장 최근에 온 값
  [[nodiscard]] std::shared_ptr<const T> latest() const {
    const std::string focus = apps_.focus();
    const std::string shown = focus.empty() ? apps_.shown() : focus;
    std::lock_guard<std::mutex> lock(mutex_);
    if (!shown.empty()) {
      const auto found = by_app_.find(shown);
      if (found != by_app_.end()) return found->second.value;
      if (!focus.empty()) return nullptr;
    }
    const Entry* newest = nullptr;
    for (const auto& [app, entry] : by_app_) {
      if (newest == nullptr || entry.sequence > newest->sequence) newest = &entry;
    }
    return newest == nullptr ? nullptr : newest->value;
  }

  [[nodiscard]] std::shared_ptr<const T> latest_from(const std::string& app) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto found = by_app_.find(app);
    return found == by_app_.end() ? nullptr : found->second.value;
  }

  [[nodiscard]] std::vector<std::string> robots() const override {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<std::string> names;
    for (const auto& [app, entry] : by_app_) names.push_back(app);
    return names;
  }

  void clear() override {
    {
      std::lock_guard<std::mutex> lock(mutex_);
      by_app_.clear();
    }
    bumped();
  }

  // 메시지 하나하나를 받는 함수 (구독 스레드에서 부른다). changed 는 몰아서 한 번이라 latest() 만 보면 사이 메시지를 놓친다 —
  // 진단 · 로그처럼 다 봐야 하는 쓰임이 TopicInbox 로 받는다. 받는 함수는 화면 상태를 만지지 않는다. 손잡이가 사라지면 끊긴다
  using Tap = std::function<void(const std::string& origin, const std::shared_ptr<const T>& message)>;
  [[nodiscard]] Connection tap(Tap fn) {
    auto entry = std::make_shared<Tap>(std::move(fn));
    {
      std::lock_guard<std::mutex> lock(taps_->mutex);
      taps_->list.push_back(entry);
    }
    std::weak_ptr<Taps> weak = taps_;
    return Connection([weak, entry] {
      if (const auto taps = weak.lock()) {
        std::lock_guard<std::mutex> lock(taps->mutex);  // 도는 중인 tap 이 끝난 뒤에 끊긴다
        std::erase(taps->list, entry);
      }
    });
  }

  // 구독 콜백 (Store 가 잇는다). origin = 보낸 App 이름
  void accept(const std::string& origin, const T& message) {
    auto value = std::make_shared<const T>(message);
    {
      std::lock_guard<std::mutex> lock(mutex_);
      by_app_[origin] = Entry{value, ++sequence_};
    }
    {
      std::lock_guard<std::mutex> lock(taps_->mutex);
      for (const auto& fn : taps_->list) (*fn)(origin, value);
    }
    received(origin);  // tap 다음에 — changed 를 받은 쪽이 이 메시지를 이미 꺼낼 수 있게
  }

  void keep(srf_engine::Subscription<T> subscription) { subscription_ = std::move(subscription); }

 private:
  struct Entry {
    std::shared_ptr<const T> value;
    std::uint64_t sequence = 0;
  };
  std::map<std::string, Entry> by_app_;  // mutex_
  std::uint64_t sequence_ = 0;             // mutex_
  struct Taps {
    std::mutex mutex;
    std::vector<std::shared_ptr<Tap>> list;  // mutex
  };
  std::shared_ptr<Taps> taps_ = std::make_shared<Taps>();
  srf_engine::Subscription<T> subscription_;
};

}  // namespace srf_viz::core
