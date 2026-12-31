#include "srf_viz/core/services/goal.hpp"

#include <chrono>
#include <memory>

#include "srf_viz/core/promise.hpp"

namespace srf_viz::core {

Task<srf_engine::ActionResult> Goal::result(std::optional<double> timeout) const {
  using Clock = std::chrono::steady_clock;
  auto promise = std::make_shared<Promise<srf_engine::ActionResult>>(*lanes_.dispatcher);
  const auto task = promise->task();
  std::optional<Clock::time_point> until;
  if (timeout) until = Clock::now() + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(*timeout));
  lanes_.watch->add([promise = std::move(promise), now = now_, until] {
    auto result = now();
    if (result.status == srf_engine::GoalStatus::Accepted && (!until || Clock::now() < *until)) return false;
    promise->resolve(std::move(result));
    return true;
  });
  return task;  // 끝나기 전에 닫히면 promise 가 사라지며 "취소됨" 으로 끝난다
}

Task<bool> Goal::cancel() const { return lanes_.stops->run(*lanes_.dispatcher, cancel_); }

}  // namespace srf_viz::core
