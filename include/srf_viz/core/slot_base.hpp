#pragma once
// 토픽 한 칸의 형식 없는 부분 (TopicSlot 의 부모): 이름 · 형식 · 수신 빈도 · 판(version) · 보낸 로봇들 · changed 신호.
#include <atomic>
#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "srf_viz/core/dispatcher.hpp"
#include "srf_viz/core/lifetime.hpp"
#include "srf_viz/core/rate.hpp"
#include "srf_viz/core/robots.hpp"
#include "srf_viz/core/signal.hpp"

namespace srf_viz::core {

class SlotBase {
 public:
  virtual ~SlotBase() = default;
  SlotBase(const SlotBase&) = delete;
  SlotBase& operator=(const SlotBase&) = delete;

  [[nodiscard]] const std::string& name() const { return name_; }
  [[nodiscard]] const std::string& type() const { return type_; }
  [[nodiscard]] bool latched() const { return latched_; }
  // app = 그 App 이 보낸 것만 ("" = 모두)
  [[nodiscard]] double hz(const std::string& app = {}) const;
  [[nodiscard]] std::optional<double> age(const std::string& app = {}) const;  // 마지막 수신부터 [s]
  [[nodiscard]] std::uint64_t count(const std::string& app = {}) const;
  // 새 값이 올 때마다 오른다. 그리기 캐시가 바뀜을 알아챌 때 쓴다
  [[nodiscard]] std::uint64_t version() const { return version_.load(); }
  // 지금까지 값을 보낸 로봇 이름 ("" = 이 App 안)
  [[nodiscard]] virtual std::vector<std::string> robots() const = 0;
  virtual void clear() = 0;

  // 화면 스레드에서 몰아서 한 번 (값이 아무리 빨리 와도 화면 한 바퀴에 한 번)
  Signal<> changed;

 protected:
  SlotBase(std::string name, std::string type, Dispatcher& dispatcher, Robots& apps, bool latched = false)
      : apps_(apps), name_(std::move(name)), type_(std::move(type)), latched_(latched), dispatcher_(dispatcher) {}
  // 값을 넣은 뒤 부른다 (구독 스레드)
  void received(const std::string& origin);
  void bumped();

  Robots& apps_;
  mutable std::mutex mutex_;

 private:
  [[nodiscard]] const Rate* rate_of(const std::string& app) const;  // mutex_ 를 잡고 부른다. 그 App 이 보낸 적 없으면 nullptr

  std::string name_;
  std::string type_;
  bool latched_;
  Dispatcher& dispatcher_;
  Rate rate_;                          // mutex_
  std::map<std::string, Rate> rates_;  // mutex_ · 보낸 App 마다
  std::atomic<std::uint64_t> version_{0};
  std::atomic<bool> notify_pending_{false};
  Lifetime lifetime_;
};

}  // namespace srf_viz::core
