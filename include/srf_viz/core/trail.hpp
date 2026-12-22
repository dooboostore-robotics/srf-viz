#pragma once
// 값 하나의 최근 기록 (물결 · 그래프용): kKeep 개. sample 은 kEvery 에 한 번만 담는다 (화면이 그릴 때마다 불러도 된다).
#include <chrono>
#include <cstddef>
#include <optional>
#include <vector>

namespace srf_viz::core {

class Trail {
 public:
  using Clock = std::chrono::steady_clock;
  static constexpr std::size_t kKeep = 60;
  static constexpr std::chrono::seconds kEvery{1};

  void push(double value) {
    if (values_.size() == kKeep) values_.erase(values_.begin());
    values_.push_back(value);
  }
  void sample(double value, Clock::time_point now = Clock::now()) {
    if (sampled_ && now - *sampled_ < kEvery) return;
    sampled_ = now;
    push(value);
  }
  [[nodiscard]] const std::vector<double>& values() const { return values_; }

 private:
  std::vector<double> values_;
  std::optional<Clock::time_point> sampled_;
};

}  // namespace srf_viz::core
