#include "srf_viz/core/services/cancel_lane.hpp"

#include <utility>

namespace srf_viz::core {

void CancelLane::add(const std::vector<std::string>& names, Ask ask, Answer answer) {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    auto& answers = waiting_[names];
    answers.push_back(std::move(answer));
    if (answers.size() > 1) return;
  }
  worker_.submit([this, names, ask = std::move(ask)] {
    std::vector<Answer> answers;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      answers = std::move(waiting_.extract(names).mapped());
    }
    const auto reply = ask();
    for (const auto& answer : answers) answer(reply);
  });
}

}  // namespace srf_viz::core
