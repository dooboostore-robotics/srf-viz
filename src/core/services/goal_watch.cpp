#include "srf_viz/core/services/goal_watch.hpp"

#include <chrono>
#include <iterator>
#include <utility>

namespace srf_viz::core {

void GoalWatch::add(Check check) {
  const std::lock_guard<std::mutex> lock(mutex_);
  if (stopping_) return;
  added_.push_back(std::move(check));
  if (!thread_.joinable()) thread_ = std::thread([this] { loop(); });
  cv_.notify_all();
}

void GoalWatch::stop() {
  {
    const std::lock_guard<std::mutex> lock(mutex_);
    stopping_ = true;
  }
  cv_.notify_all();
  if (thread_.joinable()) thread_.join();
}

void GoalWatch::loop() {
  std::vector<Check> open;
  while (true) {
    {
      std::unique_lock<std::mutex> lock(mutex_);
      const auto woken = [this] { return stopping_ || !added_.empty(); };
      if (open.empty()) cv_.wait(lock, woken);
      else cv_.wait_for(lock, std::chrono::milliseconds(100), woken);
      if (stopping_) return;
      open.insert(open.end(), std::make_move_iterator(added_.begin()), std::make_move_iterator(added_.end()));
      added_.clear();
    }
    std::erase_if(open, [](const Check& check) { return check(); });
  }
}

}  // namespace srf_viz::core
