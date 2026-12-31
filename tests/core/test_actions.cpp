// ActionService: 진짜 액션 서버에 목표 · 진행 · 결과 · 취소
#include <atomic>
#include <chrono>
#include <future>
#include <string>
#include <thread>
#include <vector>

#include "srf_engine/action/action_server.hpp"
#include "srf_engine/context.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_viz/core/queue_dispatcher.hpp"
#include "srf_viz/core/services/action_service.hpp"
#include "support/check.hpp"

using namespace srf_viz::core;
using namespace std::chrono_literals;
using srf_engine::GoalStatus;
using Text = srf_engine::msgs::String;

namespace {

// 로봇: "refuse" 는 받지 않고, "slow" 는 취소할 때까지 돌고, 나머지는 진행을 한 번 내고 끝낸다
class Robot {
 public:
  explicit Robot(srf_engine::Context& context, const std::string& name)
      : server_(context, name, [this](srf_engine::ServerGoalHandle<Text, Text>& goal) {
          ++running;
          goal.publish_feedback({"half " + goal.goal().data});
          while (goal.goal().data == "slow" && !goal.is_cancel_requested()) std::this_thread::sleep_for(1ms);
          --running;
          return Text{"done " + goal.goal().data};
        }, [this](const Text& goal) {
          ++arrived;
          if (goal.data == "late") accept.get_future().wait();  // 받아들였다는 답이 늦다
          return goal.data != "refuse";
        }) {}

  std::atomic<int> arrived{0}, running{0};
  std::promise<void> accept;

 private:
  srf_engine::ActionServer<Text, Text, Text> server_;
};

struct Screen {
  srf_engine::Context context;
  QueueDispatcher dispatcher;
  Robots apps{context, dispatcher};
  Worker worker;
  ActionService actions{context, dispatcher, apps, worker};
  Lifetime owner;

  // 화면 스레드를 돌리며 기다린다
  template <class Pred>
  bool until(Pred pred, std::chrono::milliseconds limit = 2000ms) {
    const auto end = std::chrono::steady_clock::now() + limit;
    while (!pred() && std::chrono::steady_clock::now() < end) dispatcher.drain(), std::this_thread::sleep_for(1ms);
    return pred();
  }
  template <class T>
  std::optional<Result<T>> wait(const Task<T>& task, std::chrono::milliseconds limit = 2000ms) {
    auto got = std::make_shared<std::optional<Result<T>>>();
    task.then(owner.guard(), [got](const Result<T>& r) { *got = r; });
    (void)until([&] { return got->has_value(); }, limit);
    return *got;
  }
  Task<Goal> send(const std::string& name, const std::string& goal, ActionService::GoalOptions<Text> options = {}) { return actions.send_goal<Text, Text, Text>(name, {goal}, std::move(options)); }
};

const std::string kGo = "go", kPlan = "plan";

srf_engine::Context::Options options(const std::string& name, const std::vector<std::uint16_t>& servers = {}) {
  srf_engine::Context::Options o;
  o.network.security = false;
  o.network.name = name;
  o.network.host = "127.0.0.1";
  o.network.port = 0;
  o.network.announce = false;
  for (const auto port : servers) o.network.add_server("127.0.0.1", port);
  return o;
}

}  // namespace

TEST(action_goal_is_accepted_then_tells_its_result) {
  Screen screen;
  Robot robot(screen.context, kGo);
  std::string half;
  const auto screen_thread = std::this_thread::get_id();
  std::thread::id heard_on;
  ActionService::GoalOptions<Text> options;
  options.guard = screen.owner.guard();
  options.feedback = [&](const Text& feedback) { half = feedback.data, heard_on = std::this_thread::get_id(); };
  const auto sent = screen.wait(screen.send(kGo, "there", options));
  CHECK(sent && *sent && sent->value().accepted() && !sent->value().goal_id().empty());
  const auto end = screen.wait(sent->value().result());
  CHECK(end && *end && end->value().status == GoalStatus::Succeeded && std::any_cast<Text>(end->value().result).data == "done there");
  CHECK(screen.until([&] { return half == "half there"; }) && heard_on == screen_thread);

  const auto refused = screen.wait(screen.send(kGo, "refuse"));
  CHECK(refused && *refused && !refused->value().accepted());
  CHECK(screen.wait(refused->value().result())->value().status == GoalStatus::Rejected);
  const auto nobody = screen.wait(screen.send("nothing_here", "x"));
  CHECK(nobody && !*nobody && !nobody->error().empty());
  bool threw = false;
  try {
    (void)screen.actions.open<Text, Text, srf_engine::msgs::Bool>(kGo);
  } catch (const std::logic_error&) {
    threw = true;
  }
  CHECK(threw);
}

TEST(action_goal_that_runs_holds_no_worker) {
  Screen screen;
  std::vector<std::unique_ptr<Robot>> robots;
  std::vector<Goal> goals;
  for (int i = 0; i < 3; ++i) {  // Worker 의 스레드보다 많이
    robots.push_back(std::make_unique<Robot>(screen.context, kGo + std::to_string(i)));
    const auto sent = screen.wait(screen.send(kGo + std::to_string(i), "slow"));
    CHECK(sent && *sent);
    goals.push_back(sent->value());
  }
  CHECK(screen.wait(screen.worker.run(screen.dispatcher, [] { return 1; })).has_value());
  CHECK(screen.wait(goals[0].result(0.05))->value().status == GoalStatus::Accepted);  // 아직 간다
  CHECK(screen.wait(goals[0].cancel())->value());                                      // 그 목표만
  CHECK(screen.wait(goals[0].result())->value().status == GoalStatus::Canceled);
  CHECK(robots[1]->running == 1 && robots[2]->running == 1);
  CHECK(screen.wait(screen.actions.cancel_goal(kGo + "1"))->value());
  CHECK(screen.until([&] { return robots[1]->running == 0; }) && robots[2]->running == 1);
  CHECK(!screen.wait(screen.actions.cancel_goal(kGo + "1"))->value());  // 취소할 것이 없다
}

// 앞의 긴 일 둘이 Worker 를 다 써도 취소는 곧 나가고, 그 앞에 넣은 목표는 뒤에 나가지 않는다
TEST(action_cancel_waits_for_nothing_and_no_older_goal_follows_it) {
  for (const bool targets : {false, true}) {
    Screen screen;
    Robot go(screen.context, kGo), plan(screen.context, kPlan);
    (void)screen.actions.open<Text, Text, Text>(kPlan);
    CHECK(screen.wait(screen.send(kGo, "slow"))->ok() && screen.until([&] { return go.running == 1; }));
    std::promise<void> release;
    const std::shared_future<void> held = release.get_future().share();
    for (int i = 0; i < 2; ++i) (void)screen.worker.run(screen.dispatcher, [held] { held.wait(); });
    CHECK(screen.until([&] { return screen.worker.pending() == 0; }));
    const auto waiting = screen.send(kGo, "slow"), preview = screen.send(kPlan, "slow");
    std::atomic<int> after{0};
    if (targets) {
      const auto answer = screen.wait(screen.actions.cancel_goal_to_targets({kGo, kPlan}, [&](const auto&) { ++after; }));
      CHECK(answer && *answer && answer->value().size() == 1 && answer->value()[0].value == true && after == 1);
    } else {
      CHECK(screen.wait(screen.actions.cancel_goal(kGo))->value());
    }
    CHECK(screen.until([&] { return go.running == 0; }));
    const auto later = screen.send(kGo, "there");  // 취소한 뒤에 보낸 것은 나간다
    release.set_value();
    CHECK(!screen.wait(waiting)->ok() && !screen.wait(preview)->ok());
    CHECK(screen.wait(later)->ok() && go.arrived == 2 && plan.arrived == 0);
  }
}

// 취소가 가는 중인 목표를 앞질렀다: 받아들여진 다음 바로 취소한다
TEST(action_goal_on_its_way_is_canceled_too) {
  Screen screen;
  Robot robot(screen.context, kGo);
  const auto sent = screen.send(kGo, "late");
  CHECK(screen.until([&] { return robot.arrived == 1; }));
  std::atomic<bool> stopped{false};
  (void)screen.wait(screen.actions.stop_by({kGo}, [&](const auto&) { stopped = true; }));  // 취소가 아닌 길로 멈춰도 같다
  CHECK(stopped);
  robot.accept.set_value();
  const auto answer = screen.wait(sent);
  CHECK(answer && !answer->ok());
  // 다른 액션의 취소는 가는 목표를 건드리지 않는다
  robot.accept = {};
  (void)screen.actions.open<Text, Text, Text>(kPlan);
  const auto other = screen.send(kGo, "late");
  CHECK(screen.until([&] { return robot.arrived == 2; }));
  (void)screen.wait(screen.actions.cancel_goal(kPlan));
  robot.accept.set_value();
  CHECK(screen.wait(other)->ok());
}

// 취소와 겹친 목표의 답이 안 오거나 (로봇은 받았을 수 있다) 그 취소가 실패하면 한 번 더 취소한다
TEST(action_goal_whose_answer_was_lost_is_canceled_again) {
  for (const bool accepted : {false, true}) {
    Screen screen;
    std::promise<void> answer;
    std::atomic<int> arrived{0}, cancels{0};
    auto send = screen.context.services().create_service<srf_engine::SendGoalRequest, srf_engine::SendGoalResponse>(kGo + "/send_goal", [&](const auto&) {
      ++arrived;
      answer.get_future().wait();
      if (!accepted) throw std::runtime_error("no answer");
      srf_engine::SendGoalResponse response;
      response.accepted = true;
      return response;
    });
    auto cancel = screen.context.services().create_service<srf_engine::CancelGoalRequest, srf_engine::CancelGoalResponse>(kGo + "/cancel_goal", [&](const auto&) {
      if (++cancels == 2 && accepted) throw std::runtime_error("lost");
      return srf_engine::CancelGoalResponse{true};
    });
    const auto sent = screen.send(kGo, "there");
    CHECK(screen.until([&] { return arrived == 1; }));
    CHECK(screen.wait(screen.actions.cancel_goal(kGo))->ok() && cancels == 1);
    answer.set_value();
    CHECK(!screen.wait(sent)->ok());
    CHECK(cancels == (accepted ? 3 : 2));
  }
}

// 답 없는 로봇 하나가 다른 로봇의 취소를 늦추지 않는다: 둘 다 와야 둘 다 답한다
TEST(action_cancel_goes_to_every_target_at_once) {
  srf_engine::Context one(options("one")), two(options("two"));
  std::atomic<int> arrived{0};
  std::atomic<bool> together{true};
  std::vector<srf_engine::ServiceServer> servers;
  for (auto* robot : {&one, &two}) {
    servers.push_back(robot->services().create_service<srf_engine::CancelGoalRequest, srf_engine::CancelGoalResponse>(kGo + "/cancel_goal", [&](const auto&) {
      ++arrived;
      for (int i = 0; i < 1000 && arrived < 2; ++i) std::this_thread::sleep_for(1ms);
      if (arrived < 2) together = false;
      return srf_engine::CancelGoalResponse{true};
    }));
  }
  srf_engine::Context viz(options("viz", {one.peer_network()->port(), two.peer_network()->port()}));
  QueueDispatcher dispatcher;
  Robots apps(viz, dispatcher);
  Worker worker;
  ActionService actions(viz, dispatcher, apps, worker);
  Lifetime owner;
  const auto until = [&](auto pred) {
    for (int i = 0; i < 5000 && !pred(); ++i) apps.refresh(), dispatcher.drain(), std::this_thread::sleep_for(1ms);
    return pred();
  };
  CHECK(until([&] { return apps.names().size() == 2; }));
  apps.set_focus("one");
  apps.set_targeted("two", true);
  (void)actions.open<Text, Text, Text>(kGo);
  std::optional<Result<std::vector<TargetReply<bool>>>> got;
  actions.cancel_goal_to_targets({kGo}).then(owner.guard(), [&](const auto& r) { got = r; });
  CHECK(until([&] { return got.has_value(); }));
  CHECK(*got && got->value().size() == 2 && got->value()[0].value == true && got->value()[1].value == true && together);
}

// 답 없는 로봇이 대상에 있는 채 취소를 거듭 눌러도 다른 로봇의 취소와 팔 멈추기는 바로 가고, 답 없는 로봇에는 쌓이지 않는다
TEST(action_a_silent_robot_holds_up_no_stop_of_another) {
  srf_engine::Context silent(options("silent")), live(options("live"));
  std::promise<void> release;
  const auto held = release.get_future().share();
  std::atomic<int> silent_cancels{0}, live_cancels{0}, live_stops{0};
  auto a = silent.services().create_service<srf_engine::CancelGoalRequest, srf_engine::CancelGoalResponse>(kGo + "/cancel_goal", [&](const auto&) {
    ++silent_cancels;
    held.wait_for(4s);
    return srf_engine::CancelGoalResponse{true};
  });
  auto b = live.services().create_service<srf_engine::CancelGoalRequest, srf_engine::CancelGoalResponse>(kGo + "/cancel_goal", [&](const auto&) { return ++live_cancels, srf_engine::CancelGoalResponse{true}; });
  srf_engine::Context viz(options("viz", {silent.peer_network()->port(), live.peer_network()->port()}));
  QueueDispatcher dispatcher;
  Robots apps(viz, dispatcher);
  Worker worker;
  ActionService actions(viz, dispatcher, apps, worker);
  Lifetime owner;
  const auto until = [&](auto pred, std::chrono::milliseconds limit = 5000ms) {
    const auto end = std::chrono::steady_clock::now() + limit;
    while (!pred() && std::chrono::steady_clock::now() < end) apps.refresh(), dispatcher.drain(), std::this_thread::sleep_for(1ms);
    return pred();
  };
  CHECK(until([&] { return apps.names().size() == 2; }));
  apps.set_focus("silent");
  apps.set_targeted("live", true);
  (void)actions.open<Text, Text, Text>(kGo);
  int answers = 0;
  const auto press = [&] {
    actions.cancel_goal_to_targets({kGo}).then(owner.guard(), [&](const Result<std::vector<TargetReply<bool>>>& r) { answers += r && r.value().size() == 2 && r.value()[0].value && r.value()[1].value; });
  };
  for (int i = 0; i < 10; ++i) press();
  CHECK(until([&] { return silent_cancels == 1 && live_cancels > 0; }, 500ms));
  std::this_thread::sleep_for(50ms);  // live 의 줄이 빈다
  const int before = live_cancels;
  press();
  (void)actions.stop_by({kPlan}, [&](const auto&) { ++live_stops; }, {srf_engine::net::app_named("live")});
  CHECK(until([&] { return live_cancels > before && live_stops == 1; }, 500ms));
  std::atomic<int> silent_stops{0};
  (void)actions.stop_by({kPlan}, [&](const auto&) { ++silent_stops; });  // 그 로봇의 팔 멈추기도 제 취소 뒤에 서지 않는다
  CHECK(until([&] { return silent_stops == 1; }, 500ms));
  release.set_value();
  CHECK(until([&] { return answers == 11; }));  // 누를 때마다 답이 온다
  CHECK(silent_cancels == 2);
}

// 큐에 남은 일이 Promise 를 잡고 있으면 닫을 때 "취소됨" 이 같은 큐로 온다: 그것까지 버린다
TEST(queue_dispatcher_drops_what_its_own_end_posts) {
  Lifetime owner;
  auto held = std::make_shared<int>(1);
  const std::weak_ptr<int> left = held;
  bool ran = false;
  {
    QueueDispatcher dispatcher;
    auto promise = std::make_shared<Promise<Unit>>(dispatcher);
    promise->task().then(owner.guard(), [held, &ran](const Result<Unit>&) { ran = true; });
    held.reset();
    dispatcher.post([promise] { promise->resolve(Unit{}); });
    promise.reset();
  }
  CHECK(left.expired() && !ran);
}

TEST(action_result_that_is_waited_for_ends_when_the_screen_closes) {
  srf_engine::Context context;
  QueueDispatcher dispatcher;
  Robots apps(context, dispatcher);
  Robot robot(context, kGo);
  Lifetime owner;
  std::string error;
  {
    Worker worker;
    ActionService actions(context, dispatcher, apps, worker);
    actions.send_goal<Text, Text, Text>(kGo, {"slow"}).then(owner.guard(), [&](const Result<Goal>& sent) {
      sent.value().result().then(owner.guard(), [&](const Result<srf_engine::ActionResult>& end) { error = end.error(); });
      error = "waiting";
    });
    for (int i = 0; i < 2000 && error.empty(); ++i) dispatcher.drain(), std::this_thread::sleep_for(1ms);
    CHECK(error == "waiting");
  }
  dispatcher.drain();
  CHECK(error == "cancelled");
}
