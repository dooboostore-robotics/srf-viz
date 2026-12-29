#pragma once
// 서비스 호출처럼 막힐 수 있는 일을 작업 스레드에서 돌리고, 끝나면 결과를 GUI 스레드에서 받는다 (원격 로봇이 늦게 답해도 화면이 멈추지 않게).
//   run_in_background(this, [=] { return node.call_service<Req, Res>(...); },
//                     [this](std::optional<Res> res, const std::string& error) { ... });  // error 가 비면 성공
//   work 는 부른 스레드의 대상 (보는 로봇 ★) 에게 부른다 — 그 자리에서 부른 것과 같다. 다른 App 이면 호출에 적거나 work 안에서 PublishTargetScope 로 바꾼다.
//   owner (보통 플러그인 위젯) 가 먼저 사라지면 done 은 불리지 않는다.
//   창을 닫으면 (~VizWindow) 답을 기다리던 호출을 바로 깨우고 도는 work 가 모두 끝난 뒤에 플러그인 · 노드를 지운다: work 는 모델 · 노드를 그대로 잡아도 된다.
#include <QCoreApplication>
#include <QMetaObject>
#include <QObject>
#include <QPointer>

#include <atomic>
#include <condition_variable>
#include <exception>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>

#include "srf_engine/net/publish_target_scope.hpp"
#include "srf_engine/util/i18n/error.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::qt {

namespace detail {
struct Background {
  std::mutex mutex;
  std::condition_variable idle;
  int running = 0;
  std::atomic<bool> closing{false};
};
inline Background& background() {
  static auto* all = new Background;  // 지우지 않는다: 끝날 때 도는 스레드가 있어도 되게
  return *all;
}
// 살아 있는 동안 새 일을 받지 않는다. 만들 때 도는 일이 끝나기를 기다린다
class BackgroundClosed {
 public:
  BackgroundClosed() {
    auto& all = background();
    std::unique_lock<std::mutex> lock(all.mutex);
    all.closing = true;
    all.idle.wait(lock, [&all] { return all.running == 0; });
  }
  ~BackgroundClosed() { background().closing = false; }
  BackgroundClosed(const BackgroundClosed&) = delete;
  BackgroundClosed& operator=(const BackgroundClosed&) = delete;
};
}  // namespace detail

template <class Work, class Done>
void run_in_background(QObject* owner, Work work, Done done) {
  using Result = decltype(work());
  auto& all = detail::background();
  {
    std::lock_guard<std::mutex> lock(all.mutex);
    if (all.closing) return;
    ++all.running;
  }
  QPointer<QObject> guard(owner);
  std::thread([&all, guard, to = srf_engine::net::detail::publish_target(), work = std::optional<Work>(std::move(work)), done = std::move(done)]() mutable {
    srf_engine::net::detail::call_stop() = &all.closing;
    std::optional<Result> result;
    std::string error;
    try {
      const srf_engine::net::detail::PublishTargetScope scope(to);
      result = (*work)();
    } catch (const std::exception& e) {
      error = srf_engine::i18n::local_message(e);
      if (error.empty()) error = i18n::tr("srf-viz.common.failed");
    }
    work.reset();  // 잡고 있던 것 (액션 클라이언트 …) 도 닫기 전에 놓는다
    QMetaObject::invokeMethod(
        QCoreApplication::instance(),
        [guard, done = std::move(done), result = std::move(result), error = std::move(error)]() mutable {
          if (guard) done(std::move(result), error);
        },
        Qt::QueuedConnection);
    std::lock_guard<std::mutex> lock(all.mutex);
    if (--all.running == 0) all.idle.notify_all();
  }).detach();
}

}  // namespace srf_viz::qt
