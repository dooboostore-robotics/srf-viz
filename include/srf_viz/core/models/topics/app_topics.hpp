#pragma once
// App 마다 내는 토픽: 그 App 의 소개 (srf/apps/<id>) 에서. 화면은 헤더에서 고른 App 의 것만 보인다. 묻는 일은 막히므로 작업 스레드에서.
#include <atomic>
#include <chrono>
#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "srf_viz/core/worker.hpp"

namespace srf_engine {
class Context;
}

namespace srf_viz::core {

class AppTopics {
 public:
  using Clock = std::chrono::steady_clock;
  using Topics = std::map<std::string, std::string>;  // 토픽 → 형식
  static constexpr std::chrono::milliseconds kPeriod{5000};
  static constexpr std::chrono::milliseconds kRetry{300};  // 막 붙은 App: 그 App 에게 물을 길이 아직 없다

  explicit AppTopics(srf_engine::Context& context) : context_(context) {}
  ~AppTopics() { closing_ = true; }  // 답 없는 App 을 기다리던 물음을 깨운다: 화면을 닫는 데 5 초 걸리지 않게
  AppTopics(const AppTopics&) = delete;
  AppTopics& operator=(const AppTopics&) = delete;

  // 화면 스레드에서 자주. 처음 고른 App 은 바로, 그 뒤로는 kPeriod 마다 묻는다
  void tick(const std::vector<std::string>& apps, Clock::time_point now = Clock::now());
  // 그 App 이 내는 것. 아직 묻는 중이면 빈 것, 한 번도 답하지 못한 App 이면 all: 모르는 것을 "없다" 로 감추지 않는다
  [[nodiscard]] Topics of(const std::string& app, const Topics& all) const;
  // 답이 올 때마다 오른다
  [[nodiscard]] std::uint64_t version() const { return version_.load(); }

 private:
  struct Known {
    Topics topics;
    bool asking = false, answered = false, failed = false;
    Clock::time_point first{}, next{};  // 처음 물은 때 · 다음에 물을 때
  };
  void ask(const std::string& app);

  srf_engine::Context& context_;
  mutable std::mutex mutex_;
  std::map<std::string, Known> known_;  // mutex_ · App 이름 →
  std::atomic<std::uint64_t> version_{0};
  std::atomic<bool> closing_{false};
  Worker worker_{1};  // 마지막에 — 먼저 사라지며 도는 일을 기다린다
};

}  // namespace srf_viz::core
