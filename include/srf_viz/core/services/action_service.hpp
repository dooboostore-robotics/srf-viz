#pragma once
// 액션: 목표를 보내고 (받아들였나), 진행을 듣고, 결과를 듣고, 취소한다. 엔진의 ActionClient 를 이름마다 하나씩 들고 있다. 화면 스레드에서
//   actions.open<GoalMsg, Feedback, Result>("navigate_to_pose");  // 화면이 만들어질 때
//   actions.send_goal<GoalMsg, Feedback, Result>("navigate_to_pose", goal).then(lifetime_.guard(), [this](const core::Result<Goal>& sent) {
//     if (sent && sent.value().accepted()) sent.value().result().then(lifetime_.guard(), [](const core::Result<srf_engine::ActionResult>& end) { ... });
//   });
// 멈추는 것은 로봇마다 제 줄로 간다: 앞의 긴 일도 답 없는 다른 로봇도 기다리지 않고, 아직 안 나간 목표는 버린다
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <typeindex>
#include <utility>
#include <vector>

#include "srf_engine/action/action_client.hpp"
#include "srf_engine/context.hpp"
#include "srf_engine/net/app_filter.hpp"
#include "srf_viz/core/dispatcher.hpp"
#include "srf_viz/core/i18n.hpp"
#include "srf_viz/core/lifetime.hpp"
#include "srf_viz/core/robots.hpp"
#include "srf_viz/core/services/cancel_lane.hpp"
#include "srf_viz/core/services/goal.hpp"
#include "srf_viz/core/services/goal_gate.hpp"
#include "srf_viz/core/services/goal_watch.hpp"
#include "srf_viz/core/services/service_service.hpp"
#include "srf_viz/core/services/target_reply.hpp"
#include "srf_viz/core/task.hpp"
#include "srf_viz/core/worker.hpp"

namespace srf_viz::core {

class ActionService {
 public:
  using Options = ServiceService::Options;
  template <class Feedback>
  struct GoalOptions : Options {
    Lifetime::Guard guard{};                          // feedback 을 듣는 쪽: 사라졌으면 부르지 않는다
    std::function<void(const Feedback&)> feedback{};  // 화면 스레드에서. 받아들였다는 답보다 먼저 올 수도 있다
  };

  ActionService(srf_engine::Context& context, Dispatcher& dispatcher, Robots& apps, Worker& worker)
      : context_(context), dispatcher_(dispatcher), apps_(apps), worker_(worker) {}
  ActionService(const ActionService&) = delete;
  ActionService& operator=(const ActionService&) = delete;

  // 그 액션의 진행 · 결과를 듣기 시작한다 (처음 부를 때). 같은 이름을 다른 형식으로 부르면 std::logic_error (설계 실수)
  template <class GoalMsg, class Feedback, class Result>
  std::shared_ptr<srf_engine::ActionClient<GoalMsg, Feedback, Result>> open(const std::string& name) {
    using Client = srf_engine::ActionClient<GoalMsg, Feedback, Result>;
    if (const auto found = clients_.find(name); found != clients_.end()) {
      if (found->second.type != typeid(Client)) throw std::logic_error("ActionService: action '" + name + "' has another type");
      return std::static_pointer_cast<Client>(found->second.client);
    }
    auto client = std::make_shared<Client>(context_, name);
    clients_.emplace(name, Entry{typeid(Client), client, [client](const srf_engine::net::AppFilter& to) { return client->cancel_all_goals(to); }});
    return client;
  }

  // 답은 받아들였나까지. 끝은 Goal::result 로 따로 듣는다
  template <class GoalMsg, class Feedback, class Result>
  Task<Goal> send_goal(const std::string& name, GoalMsg goal, GoalOptions<Feedback> options = {}) {
    std::function<void(const Feedback&)> feedback;
    if (options.feedback) {
      feedback = [&dispatcher = dispatcher_, guard = options.guard, heard = std::move(options.feedback)](const Feedback& one) {
        dispatcher.post([guard, heard, one] { if (guard.alive()) heard(one); });
      };
    }
    const auto to = options.app.value_or(apps_.target());
    return worker_.run(dispatcher_, [client = open<GoalMsg, Feedback, Result>(name), goal = std::move(goal), feedback = std::move(feedback), to, gate = gate_, ticket = gate_->enter(name, to), lanes = Goal::Lanes{&dispatcher_, &watch_, &lane(to).stops}] {
      if (gate->passed(ticket)) throw std::runtime_error(tr("srf-viz.web_page.sent_before_a_stop"));
      std::shared_ptr<srf_engine::ClientGoalHandle<GoalMsg, Feedback, Result>> sent;
      try {
        sent = client->send_goal(goal, feedback, to);
      } catch (const std::exception&) {
        if (!gate->canceled(ticket)) throw;
        (void)client->cancel_all_goals(to);  // 답이 안 와 로봇이 받았는지도, 목표의 번호도 모른다. 취소가 이 목표보다 먼저 갔을 수 있다
        throw std::runtime_error(tr("srf-viz.web_page.sent_before_a_stop"));
      }
      if (sent->accepted() && gate->canceled(ticket)) {
        try {
          (void)sent->cancel();
        } catch (const std::exception&) {
          (void)sent->cancel();  // 한 번 더. 또 안 되면 그 까닭이 Task 의 오류다
        }
        throw std::runtime_error(tr("srf-viz.web_page.sent_before_a_stop"));
      }
      return Goal(lanes, sent->accepted(), sent->goal_id(), [client, sent] { return sent->result(0.0); }, [client, sent] { return sent->cancel(); });
    });
  }

  // 그 App 이 하던 것을 모두 그만두게 한다 (누가 보냈든). true = 취소한 것이 있다. 먼저 open 한 이름이어야 한다
  Task<bool> cancel_goal(const std::string& name, const Options& options = {std::nullopt});
  // 대상마다 나란히, 그 안에서 names 를 차례로 (답 없는 로봇이 다른 로봇의 취소를 늦추지 않는다). after: 그 로봇의 취소가 모두 간 뒤 이어서 (names 가 같으면 하는 일도 같아야 한다: 기다리는 같은 취소는 하나로 나간다)
  Task<std::vector<TargetReply<bool>>> cancel_goal_to_targets(const std::vector<std::string>& names, std::function<void(const srf_engine::net::AppFilter&)> after = {});
  // 로봇을 움직이는 다른 일 (서비스). 목표와 같은 줄: 나가기 전에 무엇이든 취소했으면 하지 않는다. work(to) 는 막혀도 된다
  template <class Work>
  auto start_by(Work work, const Options& options = {std::nullopt}) {
    const auto to = options.app.value_or(apps_.target());
    return worker_.run(dispatcher_, [work = std::move(work), to, gate = gate_, ticket = gate_->enter({}, to)] {
      if (gate->passed(ticket)) throw std::runtime_error(tr("srf-viz.web_page.sent_before_a_stop"));
      return work(to);
    });
  }
  // 그 App 의 names 를 다른 길로 멈추는 일 (서비스 · 토픽). 취소를 기다리지 않는 제 줄, 같은 규칙. work(to) 는 막혀도 된다
  template <class Work>
  auto stop_by(const std::vector<std::string>& names, Work work, const Options& options = {std::nullopt}) {
    const auto to = options.app.value_or(apps_.target());
    gate_->cancel(names, {to});
    return lane(to).stops.run(dispatcher_, [work = std::move(work), to] { return work(to); });
  }

 private:
  using Cancel = std::function<bool(const srf_engine::net::AppFilter&)>;
  struct Entry {
    std::type_index type;
    std::shared_ptr<void> client;
    Cancel cancel;
  };

  // 로봇 하나의 멈추는 줄 둘
  struct Lane {
    CancelLane cancels;
    Worker stops{1};
  };
  Lane& lane(const srf_engine::net::AppFilter& to) { return lanes_[srf_engine::net::to_string(to)]; }

  srf_engine::Context& context_;
  Dispatcher& dispatcher_;
  Robots& apps_;
  Worker& worker_;
  std::map<std::string, Entry> clients_;                      // 도는 일은 제 client 를 붙잡는다
  std::shared_ptr<GoalGate> gate_ = std::make_shared<GoalGate>();  // worker_ 의 일이 이 객체보다 늦게 끝날 수 있다
  GoalWatch watch_;
  std::map<std::string, Lane> lanes_;  // 받을 App → 줄
};

}  // namespace srf_viz::core
