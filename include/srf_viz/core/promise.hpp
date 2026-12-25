#pragma once
// Promise: 작업 스레드가 resolve / reject 로 Task 를 끝낸다. 끝내지 않고 사라지면 tr("cancelled").
#include <memory>
#include <mutex>
#include <string>
#include <utility>

#include "srf_viz/core/dispatcher.hpp"
#include "srf_viz/core/task.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::core {

template <class T>
class Promise {
 public:
  explicit Promise(Dispatcher& dispatcher) : state_(std::make_shared<typename Task<T>::State>(dispatcher)) {}
  // 끝내지 않고 사라지면 tr("cancelled") 으로 끝낸다 (기다리던 쪽이 영영 처리 중으로 남지 않게)
  ~Promise() {
    if (state_ && !settled_) settle(Result<T>::failure(tr("srf-viz.promise.cancelled")));
  }
  Promise(Promise&&) noexcept = default;
  Promise& operator=(Promise&&) noexcept = default;
  Promise(const Promise&) = delete;
  Promise& operator=(const Promise&) = delete;

  [[nodiscard]] Task<T> task() const { return Task<T>(state_); }
  void resolve(T value) { settle(Result<T>::success(std::move(value))); }
  void reject(std::string error) { settle(Result<T>::failure(std::move(error))); }

 private:
  void settle(Result<T> result) {
    if (settled_) return;
    settled_ = true;
    std::unique_lock<std::mutex> lock(state_->mutex);
    state_->result = std::move(result);
    Task<T>::deliver_state(state_, std::move(lock));
  }

  std::shared_ptr<typename Task<T>::State> state_;
  bool settled_ = false;
};

}  // namespace srf_viz::core
