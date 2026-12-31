#pragma once
// Future (Promise 짝은 promise.hpp): 작업 스레드에서 끝난 일의 결과를 화면 스레드로 돌려준다.
//   services.call_service<Req, Res>("map_save", req).then(lifetime_.guard(), [this](const core::Result<Res>& r) {
//     if (!r) ui.toast(r.error(), Tone::Error); else ...;
//   });
// then 콜백은 Dispatcher 로 화면 스레드에서 한 번만 돈다. guard 의 주인이 사라졌으면 부르지 않는다.
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>

#include "srf_viz/core/dispatcher.hpp"
#include "srf_viz/core/lifetime.hpp"
#include "srf_viz/core/result.hpp"

namespace srf_viz::core {

template <class T>
class Promise;

template <class T>
class Task {
 public:
  using Callback = std::function<void(const Result<T>&)>;

  Task() = default;

  // 결과를 화면 스레드에서 받는다. 한 Task 에 콜백 하나 (다시 부르면 바꾼다)
  void then(Lifetime::Guard guard, Callback callback) const {
    if (!state_) return;
    std::unique_lock<std::mutex> lock(state_->mutex);
    state_->guard = std::move(guard);
    state_->callback = std::move(callback);
    if (state_->result) deliver(std::move(lock));
  }

  [[nodiscard]] bool valid() const { return static_cast<bool>(state_); }
  [[nodiscard]] bool done() const {
    if (!state_) return true;
    std::lock_guard<std::mutex> lock(state_->mutex);
    return state_->result.has_value();
  }

 private:
  friend class Promise<T>;
  struct State {
    explicit State(Dispatcher& d) : dispatcher(d) {}
    Dispatcher& dispatcher;
    std::mutex mutex;
    std::optional<Result<T>> result;
    Callback callback;
    Lifetime::Guard guard;
    bool delivered = false;
  };

  explicit Task(std::shared_ptr<State> state) : state_(std::move(state)) {}

  void deliver(std::unique_lock<std::mutex> lock) const { deliver_state(state_, std::move(lock)); }

  static void deliver_state(const std::shared_ptr<State>& state, std::unique_lock<std::mutex> lock) {
    if (state->delivered || !state->callback || !state->result) return;
    state->delivered = true;
    lock.unlock();
    state->dispatcher.post([state] {
      if (state->guard.alive()) state->callback(*state->result);
    });
  }

  std::shared_ptr<State> state_;
};

}  // namespace srf_viz::core
