#pragma once
// 큐 Dispatcher: post 는 큐에 쌓고, 화면 스레드의 루프가 drain() 으로 꺼내 돌린다. wake 는 루프를 깨우는 훅 (없어도 된다)
#include <cstddef>
#include <deque>
#include <functional>
#include <mutex>
#include <utility>

#include "srf_viz/core/dispatcher.hpp"

namespace srf_viz::core {

class QueueDispatcher final : public Dispatcher {
 public:
  explicit QueueDispatcher(std::function<void()> wake = {}) : wake_(std::move(wake)) {}

  // 안 돌린 일은 버린다. 하나씩: 버려지는 일이 잡고 있던 Promise 가 "취소됨" 을 여기로 post 한다
  ~QueueDispatcher() override {
    std::function<void()> fn;
    do {
      fn = nullptr;
      std::lock_guard<std::mutex> lock(mutex_);
      wake_ = nullptr;
      if (queue_.empty()) break;
      fn = std::move(queue_.front());
      queue_.pop_front();
    } while (true);
  }

  void post(std::function<void()> fn) override {
    std::function<void()> wake;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      queue_.push_back(std::move(fn));
      wake = wake_;
    }
    if (wake) wake();
  }

  // 화면 스레드에서. 도는 동안 새로 들어온 것도 돌린다. 돌린 개수
  std::size_t drain() {
    std::size_t count = 0;
    for (;;) {
      std::function<void()> fn;
      {
        std::lock_guard<std::mutex> lock(mutex_);
        if (queue_.empty()) return count;
        fn = std::move(queue_.front());
        queue_.pop_front();
      }
      fn();
      ++count;
    }
  }

 private:
  std::mutex mutex_;
  std::deque<std::function<void()>> queue_;
  std::function<void()> wake_;
};

}  // namespace srf_viz::core
