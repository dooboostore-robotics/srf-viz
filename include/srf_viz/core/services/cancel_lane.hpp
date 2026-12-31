#pragma once
// 로봇 하나에게 가는 취소의 줄. 하나씩 나가고, 아직 안 나간 같은 취소가 있으면 거기에 얹힌다: 답 없는 로봇에 거듭 눌러도 도는 것 하나 · 기다리는 것 하나뿐이다
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "srf_viz/core/services/target_reply.hpp"
#include "srf_viz/core/worker.hpp"

namespace srf_viz::core {

class CancelLane {
 public:
  using Ask = std::function<TargetReply<bool>()>;                  // 막힌다
  using Answer = std::function<void(const TargetReply<bool>&)>;  // 작업 스레드에서

  // names 가 같으면 같은 취소다 (먼저 것의 ask 를 쓴다). 나가기 전에 닫히면 answer 는 불리지 않고 사라진다
  void add(const std::vector<std::string>& names, Ask ask, Answer answer);

 private:
  std::mutex mutex_;
  std::map<std::vector<std::string>, std::vector<Answer>> waiting_;
  Worker worker_{1};  // 마지막: 도는 일이 위의 것을 쓴다
};

}  // namespace srf_viz::core
