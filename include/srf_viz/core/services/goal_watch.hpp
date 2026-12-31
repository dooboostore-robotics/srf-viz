#pragma once
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace srf_viz::core {

// 보낸 목표가 끝났는지 되묻는 스레드 하나 (ActionClient 는 끝을 future 로만 준다). 목표가 없으면 잔다
class GoalWatch {
 public:
  using Check = std::function<bool()>;  // 끝났나. 던지지 않는다

  GoalWatch() = default;
  ~GoalWatch() { stop(); }
  GoalWatch(const GoalWatch&) = delete;
  GoalWatch& operator=(const GoalWatch&) = delete;

  void add(Check check);
  void stop();

 private:
  void loop();

  std::mutex mutex_;
  std::condition_variable cv_;
  std::vector<Check> added_;
  bool stopping_ = false;
  std::thread thread_;
};

}  // namespace srf_viz::core
