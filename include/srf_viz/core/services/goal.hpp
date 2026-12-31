#pragma once
#include <functional>
#include <optional>
#include <string>
#include <utility>

#include "srf_engine/action/action_result.hpp"
#include "srf_viz/core/dispatcher.hpp"
#include "srf_viz/core/services/goal_watch.hpp"
#include "srf_viz/core/task.hpp"
#include "srf_viz/core/worker.hpp"

namespace srf_viz::core {

// 보낸 목표 하나 (ActionService::send_goal 의 답). 화면 스레드에서, ActionService 가 있는 동안만
class Goal {
 public:
  [[nodiscard]] bool accepted() const { return accepted_; }
  [[nodiscard]] const std::string& goal_id() const { return goal_id_; }
  // 끝나면 온다 (안 봐도 된다). timeout [s] 이 지나도록 안 끝났으면 상태가 Accepted 다 (엔진의 result(timeout) 과 같다)
  [[nodiscard]] Task<srf_engine::ActionResult> result(std::optional<double> timeout = std::nullopt) const;
  // 이 목표만 취소한다. true = 취소했다
  Task<bool> cancel() const;

 private:
  friend class ActionService;
  // 목표가 쓰는 ActionService 의 것
  struct Lanes {
    Dispatcher* dispatcher;
    GoalWatch* watch;
    Worker* stops;
  };
  Goal(const Lanes& lanes, bool accepted, std::string goal_id, std::function<srf_engine::ActionResult()> now, std::function<bool()> cancel)
      : lanes_(lanes), accepted_(accepted), goal_id_(std::move(goal_id)), now_(std::move(now)), cancel_(std::move(cancel)) {}

  Lanes lanes_;
  bool accepted_;
  std::string goal_id_;
  std::function<srf_engine::ActionResult()> now_;  // 기다리지 않고 묻는다
  std::function<bool()> cancel_;                   // 막힌다
};

}  // namespace srf_viz::core
