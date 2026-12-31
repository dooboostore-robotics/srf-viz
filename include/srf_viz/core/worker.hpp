#pragma once
// 막히는 일 (서비스 호출 · 파일) 을 도는 작업 스레드 묶음. 떼어 둔 스레드는 없다: 소멸자가 도는 일을 기다리고,
// 아직 시작 못 한 일은 버린다 (그 일의 Task 는 "취소됨" 으로 끝난다 — Task 쪽이 처리).
//   worker.run(dispatcher, [] { return copy(); }).then(lifetime_.guard(), [this](const Result<R>& r) { ... });
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

#include "srf_engine/util/i18n/error.hpp"
#include "srf_viz/core/dispatcher.hpp"
#include "srf_viz/core/i18n.hpp"
#include "srf_viz/core/promise.hpp"
#include "srf_viz/core/task.hpp"

namespace srf_viz::core {

class Worker {
 public:
  explicit Worker(std::size_t threads = 2);
  ~Worker();
  Worker(const Worker&) = delete;
  Worker& operator=(const Worker&) = delete;

  // false = 이미 멈추는 중 (일을 받지 않았다)
  bool submit(std::function<void()> job);
  [[nodiscard]] std::size_t pending() const;

  // 결과는 dispatcher 의 화면 스레드로. work() 가 던진 예외는 Result 의 error 가 된다. 값이 없는 일 (void) 은 Task<Unit>
  template <class Work, class Raw = std::invoke_result_t<Work&>, class R = std::conditional_t<std::is_void_v<Raw>, Unit, Raw>>
  Task<R> run(Dispatcher& dispatcher, Work work) {
    auto promise = std::make_shared<Promise<R>>(dispatcher);
    Task<R> task = promise->task();
    submit([promise, work = std::move(work)]() mutable {
      try {
        if constexpr (std::is_void_v<Raw>) {
          work();
          promise->resolve(Unit{});
        } else {
          promise->resolve(work());
        }
      } catch (const std::exception& e) {
        promise->reject(srf_engine::i18n::local_message(e));
      } catch (...) {
        promise->reject(tr("srf-viz.worker.unknown_error"));
      }
    });
    return task;  // submit 이 거절되면 promise 가 사라지며 "취소됨" 으로 끝난다
  }

 private:
  void loop();

  mutable std::mutex mutex_;
  std::condition_variable wake_;
  std::deque<std::function<void()>> jobs_;
  bool stopping_ = false;
  std::vector<std::thread> threads_;
};

}  // namespace srf_viz::core
