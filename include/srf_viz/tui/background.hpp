#pragma once
// 터미널 Viz 에서 막힐 수 있는 일 (서비스 호출) 을 작업 스레드에서 돌린다: 화면은 0.1 초마다 다시 그리니, 그릴 때 take() 로 결과를 가져간다.
//   Background<std::string> job;  job.start([=] { return call(...); });   // 돌고 있으면 start 는 false (한 번에 하나)
//   if (auto done = job.take()) status = done->error.empty() ? done->value : done->error;
//   소멸자는 돌고 있는 일이 끝나길 기다린다 (RPC 시간 제한까지) — 탭이 사라진 뒤 노드를 건드리지 않게.
#include <exception>
#include <future>
#include <optional>
#include <string>
#include <utility>

#include "srf_viz/core/i18n.hpp"
#include "srf_engine/util/i18n/error.hpp"

namespace srf_viz::tui {

template <class T>
class Background {
 public:
  struct Done {
    std::optional<T> value;
    std::string error;  // 비면 성공
  };

  template <class Work>
  bool start(Work work) {
    if (busy()) return false;
    future_ = std::async(std::launch::async, [work = std::move(work)]() mutable {
      Done done;
      try {
        done.value = work();
      } catch (const std::exception& e) {
        done.error = srf_engine::i18n::local_message(e);
        if (done.error.empty()) done.error = tr("srf-viz.common.failed");
      }
      return done;
    });
    return true;
  }
  [[nodiscard]] bool busy() const { return future_.valid() && future_.wait_for(std::chrono::seconds(0)) != std::future_status::ready; }
  // 끝난 결과 (한 번만). 아직이거나 시작하지 않았으면 비운다
  std::optional<Done> take() {
    if (!future_.valid() || busy()) return std::nullopt;
    return future_.get();
  }

 private:
  std::future<Done> future_;
};

}  // namespace srf_viz::tui
