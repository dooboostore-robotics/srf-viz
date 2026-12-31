#include "srf_viz/core/services/action_service.hpp"

#include <mutex>

#include "srf_viz/core/promise.hpp"

namespace srf_viz::core {

Task<bool> ActionService::cancel_goal(const std::string& name, const Options& options) {
  const auto to = options.app.value_or(apps_.target());
  gate_->cancel({name}, {to});
  const auto done = std::make_shared<Promise<bool>>(dispatcher_);
  lane(to).cancels.add({name}, [cancel = clients_.at(name).cancel, to] { return std::move(ask_each<bool>({to}, cancel).front()); }, [done](const TargetReply<bool>& reply) {
    if (reply.value) done->resolve(*reply.value);
    else done->reject(reply.error);
  });
  return done->task();
}

Task<std::vector<TargetReply<bool>>> ActionService::cancel_goal_to_targets(const std::vector<std::string>& names, std::function<void(const srf_engine::net::AppFilter&)> after) {
  apps_.commanded();
  std::vector<Cancel> cancels;
  for (const auto& name : names) cancels.push_back(clients_.at(name).cancel);
  const auto stop = [cancels = std::move(cancels), after = std::move(after)](const srf_engine::net::AppFilter& to) {
    bool canceled = false;
    for (const auto& cancel : cancels) canceled = cancel(to) || canceled;
    if (after) after(to);
    return canceled;
  };
  const auto targets = apps_.target_filters();
  gate_->cancel(names, targets);

  struct Round {  // 대상 모두의 답을 모은다
    std::mutex mutex;
    std::vector<TargetReply<bool>> replies;
    std::size_t left;
    Promise<std::vector<TargetReply<bool>>> done;
    Round(std::size_t targets, Dispatcher& dispatcher) : replies(targets), left(targets), done(dispatcher) {}
  };
  const auto round = std::make_shared<Round>(targets.size(), dispatcher_);
  for (std::size_t i = 0; i < targets.size(); ++i) {
    lane(targets[i]).cancels.add(names, [stop, to = targets[i]] { return std::move(ask_each<bool>({to}, stop).front()); }, [round, i](const TargetReply<bool>& reply) {
      std::lock_guard<std::mutex> lock(round->mutex);
      round->replies[i] = reply;
      if (--round->left == 0) round->done.resolve(std::move(round->replies));
    });
  }
  return round->done.task();
}

}  // namespace srf_viz::core
