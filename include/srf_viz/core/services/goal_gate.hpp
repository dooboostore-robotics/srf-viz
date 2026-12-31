#pragma once
#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "srf_engine/net/app_filter.hpp"

namespace srf_viz::core {

// 취소가 먼저 보낸 목표보다 앞지를 때 그 목표가 뒤에 살아남지 않게 한다 (어느 스레드든)
class GoalGate {
 public:
  struct Ticket {
    std::uint64_t cancels;  // 보내라고 한 때까지의 취소 수
    std::string action, app;
  };

  [[nodiscard]] Ticket enter(const std::string& action, const srf_engine::net::AppFilter& to) const;
  void cancel(const std::vector<std::string>& actions, const std::vector<srf_engine::net::AppFilter>& targets);

  // 그 뒤로 무엇이든 취소했나: 아직 안 나간 목표는 보내지 않는다 (웹의 refuseWaiting 과 같다)
  [[nodiscard]] bool passed(const Ticket& ticket) const;
  // 그 뒤로 이 액션을 이 App 에서 취소했나: 가는 사이에 앞질렀을 수 있으니 받아들여졌어도 다시 취소한다
  [[nodiscard]] bool canceled(const Ticket& ticket) const;

 private:
  mutable std::mutex mutex_;
  std::uint64_t cancels_ = 0;
  std::map<std::string, std::map<std::string, std::uint64_t>> last_;  // 액션 → App → 마지막 취소가 몇 번째였나
};

}  // namespace srf_viz::core
