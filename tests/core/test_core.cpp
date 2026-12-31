#include "srf_viz/core/rate.hpp"
// core 단위 시험: Signal · Task · Worker · TopicService · ServiceService · Store · Robots (액션은 test_actions.cpp).
#include <chrono>
#include <thread>

#include "srf_engine/context.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/node.hpp"
#include "srf_viz/core/queue_dispatcher.hpp"
#include "srf_viz/core/key.hpp"
#include "srf_viz/core/navigator.hpp"
#include "srf_viz/core/presentation/pages/main_menu_model.hpp"
#include "srf_viz/core/services/service_service.hpp"
#include "srf_viz/core/services/topic_service.hpp"
#include "srf_viz/core/store.hpp"
#include "srf_viz/core/worker.hpp"
#include "support/check.hpp"

using namespace srf_viz::core;
using namespace std::chrono_literals;

namespace {

// 조건이 맞을 때까지 화면 스레드 (dispatcher) 를 돌린다
template <class Pred>
bool pump_until(QueueDispatcher& dispatcher, Pred pred, std::chrono::milliseconds limit = 2000ms) {
  const auto end = std::chrono::steady_clock::now() + limit;
  while (std::chrono::steady_clock::now() < end) {
    dispatcher.drain();
    if (pred()) return true;
    std::this_thread::sleep_for(2ms);
  }
  dispatcher.drain();
  return pred();
}

}  // namespace

TEST(signal_disconnects_with_connection) {
  Signal<int> signal;
  int sum = 0;
  {
    Connection c = signal.connect([&](int v) { sum += v; });
    signal.fire(2);
  }
  signal.fire(5);
  CHECK(sum == 2);
  CHECK(signal.size() == 0);
}

TEST(signal_disconnect_during_fire_skips_later_slot) {
  Signal<> signal;
  Connection second;
  int calls = 0;
  Connection first = signal.connect([&] { second.disconnect(); });
  second = signal.connect([&] { ++calls; });
  signal.fire();
  CHECK(calls == 0);
}

TEST(task_delivers_on_dispatcher_and_skips_dead_owner) {
  QueueDispatcher dispatcher;
  Promise<int> promise(dispatcher);
  Task<int> task = promise.task();
  int got = 0;
  {
    Lifetime owner;
    task.then(owner.guard(), [&](const Result<int>& r) { got = r.value(); });
    promise.resolve(7);
    CHECK(got == 0);  // 화면 스레드가 돌기 전에는 안 부른다
    dispatcher.drain();
    CHECK(got == 7);
  }
  Promise<int> late(dispatcher);
  {
    Lifetime owner;
    late.task().then(owner.guard(), [&](const Result<int>&) { got = -1; });
  }
  late.resolve(1);
  dispatcher.drain();
  CHECK(got == 7);  // 주인이 사라져 부르지 않았다
}

TEST(promise_dropped_reports_cancelled) {
  QueueDispatcher dispatcher;
  std::string error;
  Lifetime owner;
  {
    Promise<int> promise(dispatcher);
    promise.task().then(owner.guard(), [&](const Result<int>& r) { error = r.error(); });
  }
  dispatcher.drain();
  CHECK(error == "cancelled");
}

TEST(worker_run_returns_value_error_and_unit) {
  QueueDispatcher dispatcher;
  Worker worker;
  Lifetime owner;
  int value = 0;
  std::string error;
  bool unit = false;
  worker.run(dispatcher, [] { return 41 + 1; }).then(owner.guard(), [&](const Result<int>& r) { value = r.value(); });
  worker.run(dispatcher, []() -> int { throw std::runtime_error("boom"); }).then(owner.guard(), [&](const Result<int>& r) { error = r.error(); });
  worker.run(dispatcher, [] {}).then(owner.guard(), [&](const Result<Unit>& r) { unit = r.ok(); });
  CHECK(pump_until(dispatcher, [&] { return value == 42 && error == "boom" && unit; }));
}

TEST(service_call_reaches_service_off_screen_thread) {
  srf_engine::Context context;
  QueueDispatcher dispatcher;
  Robots apps(context, dispatcher);
  Worker worker;
  ServiceService services(context, dispatcher, apps, worker);
  srf_engine::Node server(context, "server", {{"node_diagnostics_period", 0.0}});
  const auto screen = std::this_thread::get_id();
  std::thread::id handled_on;
  server.create_service<srf_engine::msgs::TriggerRequest, srf_engine::msgs::TriggerResponse>(
      "save", [&](const srf_engine::msgs::TriggerRequest&) {
        handled_on = std::this_thread::get_id();
        return srf_engine::msgs::TriggerResponse{true, "saved"};
      });
  Lifetime owner;
  std::string message;
  services.call_service<srf_engine::msgs::TriggerRequest, srf_engine::msgs::TriggerResponse>("save", {})
      .then(owner.guard(), [&](const auto& r) { message = r ? r->message : r.error(); });
  CHECK(pump_until(dispatcher, [&] { return !message.empty(); }));
  CHECK(message == "saved");
  CHECK(handled_on != screen);

  // read: 답에서 화면이 쓸 것만, 거절은 오류로
  std::string error;
  services.call_service<srf_engine::msgs::TriggerRequest, srf_engine::msgs::TriggerResponse>("save", {}, [](const srf_engine::msgs::TriggerResponse& answer) { throw std::runtime_error("not " + answer.message); })
      .then(owner.guard(), [&](const Result<Unit>& r) { error = r.error(); });
  CHECK(pump_until(dispatcher, [&] { return !error.empty(); }) && error == "not saved");
  // 대상 모두: 없는 App 은 제 줄에 오류로, 나머지는 부른다
  apps.seen(context.name()), apps.seen("away");
  apps.select_all();
  std::vector<TargetReply<srf_engine::msgs::TriggerResponse>> each;
  services.call_service_to_targets<srf_engine::msgs::TriggerRequest, srf_engine::msgs::TriggerResponse>("save", {}).then(owner.guard(), [&](const auto& r) { each = r.value(); });
  CHECK(pump_until(dispatcher, [&] { return each.size() == 2; }));
  for (const auto& one : each) CHECK(one.value.has_value() == (one.name == context.name()) && one.error.empty() == one.value.has_value());
}

TEST(store_shares_one_slot_per_topic_and_notifies_once) {
  srf_engine::Context context;
  QueueDispatcher dispatcher;
  Robots apps(context, dispatcher);
  Store store(context, dispatcher, apps);
  auto& a = store.topic<srf_engine::msgs::String>("chatter");
  auto& b = store.topic<srf_engine::msgs::String>("chatter");
  CHECK(&a == &b);
  bool threw = false;
  try {
    (void)store.topic<srf_engine::msgs::Imu>("chatter");
  } catch (const std::logic_error&) {
    threw = true;
  }
  CHECK(threw);

  int notified = 0;
  Connection c = a.changed.connect([&] { ++notified; });
  srf_engine::Node talker(context, "talker", {{"node_diagnostics_period", 0.0}});
  for (int i = 0; i < 5; ++i) talker.publish("chatter", srf_engine::msgs::String{"hi " + std::to_string(i)});
  CHECK(pump_until(dispatcher, [&] { return a.count() == 5; }));
  dispatcher.drain();
  CHECK(a.latest() && a.latest()->data == "hi 4");
  CHECK(notified >= 1 && notified <= 5);  // 몰아서 (화면 한 바퀴에 한 번)
  CHECK(store.all().size() == 1);
  CHECK(a.count("robot") == 0 && !a.age("robot") && !a.latched() && store.topic<srf_engine::msgs::String>("note", srf_engine::QOS_LATCHED).latched());
  store.clear();  // the values, not the subscription
  CHECK(!a.latest());
  talker.publish("chatter", srf_engine::msgs::String{"again"});
  CHECK(pump_until(dispatcher, [&] { return a.latest() != nullptr; }));
}

TEST(store_waits_for_a_callback_that_runs_before_it_goes) {
  srf_engine::Context context;
  QueueDispatcher dispatcher;
  Robots apps(context, dispatcher);
  std::atomic<bool> running{false}, done{false};
  Connection slow;
  std::thread sender;
  srf_engine::Node talker(context, "talker", {{"node_diagnostics_period", 0.0}});
  {
    Store store(context, dispatcher, apps);
    slow = store.topic<srf_engine::msgs::String>("chatter").tap([&](const auto&, const auto&) {
      running = true;
      std::this_thread::sleep_for(std::chrono::milliseconds(150));
      done = true;
    });
    sender = std::thread([&] { talker.publish("chatter", srf_engine::msgs::String{"hi"}); });
    CHECK(pump_until(dispatcher, [&] { return running.load(); }) && !done);
  }
  CHECK(done);  // the Robots and the Dispatcher that it uses go next
  sender.join();
}

TEST(topic_commands_keep_the_robot_that_got_them) {
  for (const bool all : {false, true}) {
    srf_engine::Context context;
    QueueDispatcher dispatcher;
    Robots apps(context, dispatcher);
    Store store(context, dispatcher, apps);
    TopicService topics(store);
    apps.prefer({"b"}, "b");
    apps.seen("a");
    if (all) topics.publish_to_targets("goal", srf_engine::msgs::String{""});
    else topics.publish("goal", srf_engine::msgs::String{""});
    apps.seen("b");
    CHECK(apps.targets() == std::vector<std::string>{"a"});
  }
}

TEST(key_printable) {
  CHECK(Key("a").printable());
  CHECK(Key("가").printable());
  CHECK(Key("space").text() == " ");
  CHECK(!Key("enter").printable());
  CHECK(!Key("up").printable());
  CHECK(Key("7").is_digit());
}

TEST(navigator_makes_registered_routes) {
  struct Page {
    std::string mode;
  };
  Navigator<Page> nav;
  nav.route("map", [](const Params& p) { return std::make_unique<Page>(Page{p.get<std::string>("mode", "view")}); });
  CHECK(nav.make("map", Params().set("mode", "goal"))->mode == "goal");
  CHECK(nav.make("map")->mode == "view");
  CHECK(nav.make("nope") == nullptr);
}

TEST(apps_focus_and_label) {
  srf_engine::Context context;
  QueueDispatcher dispatcher;
  Robots apps(context, dispatcher);
  int changed = 0;
  Connection c = apps.changed.connect([&] { ++changed; });
  apps.seen("pak");
  apps.seen("pak");
  apps.seen("pa23");
  dispatcher.drain();
  CHECK(apps.names() == (std::vector<std::string>{"pa23", "pak"}));
  CHECK(changed == 2);
  apps.set_focus("pak");
  CHECK(apps.target().entries().front().name == "pak");
  CHECK(apps.label("pak") == "pak");  // id 를 모르면 이름만
  apps.identify("pak", "00f7d6c3aaaaaaaa");
  CHECK(apps.label("pak") == "pak#00f7d6");  // "이름#id" — 별칭 없음
  CHECK(apps.label("") == "this app");
  CHECK(app_label("probe", "") == "probe" && app_label("viz", "0123456789abcdef") == "viz#012345");
}

// 대상 (명령을 같이 받는 로봇들) · 기준 ★ (하나, 대상 안) · 저장한 고름 (이름) · 보낼 필터
TEST(apps_targets_and_reference) {
  srf_engine::Context context;
  QueueDispatcher dispatcher;
  Robots apps(context, dispatcher);
  CHECK(apps.targets().empty() && apps.focus().empty() && apps.targets_text().empty());
  CHECK(apps.target_filters().size() == 1 && apps.target_filters()[0].any());  // 로봇 없음 = 모두
  apps.seen("robot1");
  apps.seen("robot2");
  dispatcher.drain();
  CHECK(apps.targets() == (std::vector<std::string>{"robot1"}) && apps.focus() == "robot1");  // 첫 로봇 = 대상 + 기준
  apps.set_targeted("robot2", true);
  CHECK(apps.targets().size() == 2 && apps.focus() == "robot1");
  CHECK(apps.targets_text() == "★ robot1 +1");
  CHECK(apps.target().entries().front().name == "robot1");                    // 기준에게만 (목표 · initialpose)
  CHECK(apps.target_filters().size() == 2 && apps.target_filters()[1].entries().front().name == "robot2");  // 대상 모두 (텔레옵 · 정지)
  apps.set_targeted("robot1", false);                       // 기준을 빼면 남은 대상이 기준
  CHECK(apps.targets() == (std::vector<std::string>{"robot2"}) && apps.focus() == "robot2");
  apps.set_targeted("robot2", false);                       // 마지막 대상은 못 뺀다
  CHECK(apps.targets() == (std::vector<std::string>{"robot2"}));
  apps.select_all();
  CHECK(apps.targets().size() == 2 && apps.focus() == "robot2");
  apps.select_none();                                       // 기준만 남는다
  CHECK(apps.targets() == (std::vector<std::string>{"robot2"}));
  apps.set_focus("robot1");                                 // ★ 을 대상 밖 로봇에: 대상에도
  CHECK(apps.targeted("robot1") && apps.focus() == "robot1");
  const auto rows = apps.rows();
  CHECK(rows.size() == 2 && rows[0].reference && rows[0].targeted && rows[0].live && rows[1].targeted && !rows[1].reference);

  // 받는 것 (구독 · 서비스) 이 없는 App (중계만 하는 router): 먼저 붙었어도 로봇이 있으면 대상이 아니고, 모두 선택에도 안 든다
  {
    Robots through(context, dispatcher);
    through.seen("router");
    through.receives("router", false);
    CHECK(through.targets() == (std::vector<std::string>{"router"}));  // 혼자면 남긴다 (대상이 비면 명령이 모두에게 간다)
    through.seen("t1");
    CHECK(through.targets() == (std::vector<std::string>{"t1"}) && through.focus() == "t1");
    through.seen("t2");
    through.select_all();
    CHECK(through.targets() == (std::vector<std::string>{"t1", "t2"}));
  }

  // 다시 켜지는 로봇은 받는 것이 잠깐 없다: 고르거나 부린 로봇이면 명령은 그대로 그 로봇의 것이다 (다른 로봇이 대신 움직이지 않게)
  for (const std::string by : {"nobody", "command", "hand", "last time"}) {
    Robots restarted(context, dispatcher);
    if (by == "last time") restarted.prefer({"a"}, "a");
    restarted.seen("a"), restarted.seen("b");
    restarted.receives("a", true), restarted.receives("b", true);
    if (by == "command") restarted.commanded();
    if (by == "hand") restarted.set_focus("a");
    restarted.receives("a", false);
    CHECK(restarted.targets() == std::vector<std::string>{by == "nobody" ? "b" : "a"} && restarted.focus() == restarted.targets()[0]);
  }

  // 켜지는 중에 처음 만난 로봇도 같다: 첫 소식이 "받는 것 없음" 이다
  for (const bool by_hand : {false, true}) {
    Robots booting(context, dispatcher);
    if (!by_hand) booting.prefer({"a"}, "a");
    booting.seen("b"), booting.receives("b", true);
    booting.seen("a");
    if (by_hand) booting.set_targeted("b", false), booting.set_focus("a"), booting.set_targeted("b", false);
    booting.receives("a", false);
    booting.seen("c");  // 또 다른 로봇이 붙어도
    CHECK(booting.targets() == std::vector<std::string>{"a"} && booting.focus() == "a");
  }
  // 받는 것이 없는 App 은 부릴 수 없다: 누른 뒤에 로봇이 붙어도 로봇에게 간다
  {
    Robots pressed(context, dispatcher);
    pressed.seen("router"), pressed.receives("router", false);
    pressed.commanded();
    pressed.seen("t1");
    CHECK(pressed.targets() == std::vector<std::string>{"t1"} && pressed.focus() == "t1");
  }

  // 저장한 고름 (이름): 아직 안 붙은 로봇도 붙으면 대상 · 기준이 된다
  Robots later(context, dispatcher);
  later.prefer({"b", "c"}, "c");
  later.seen("a");
  CHECK(later.targets() == (std::vector<std::string>{"a"}) && later.focus() == "a");  // 고른 것이 하나도 없으면 첫 로봇
  later.seen("c");
  CHECK(later.targets() == (std::vector<std::string>{"c"}) && later.focus() == "c");  // 저절로 뽑힌 a 는 물러난다: 아무도 고르지 않았다
  later.seen("b");
  CHECK(later.targets() == (std::vector<std::string>{"b", "c"}) && later.focus() == "c");
  later.prefer({"a"}, "a");  // 이미 붙은 로봇에는 바로
  CHECK(later.targets() == (std::vector<std::string>{"a"}) && later.focus() == "a");

  Robots chosen(context, dispatcher);
  chosen.prefer({"c"}, "c");
  chosen.seen("a");
  chosen.set_focus("a");  // 고르면 저장한 것은 끝: 나중에 붙어도 다음 명령이 그 로봇으로 가지 않는다
  chosen.seen("c");
  CHECK(chosen.focus() == "a" && !chosen.targeted("c"));

  Robots kept(context, dispatcher);  // 사람이 그대로 두기로 한 것은 물러나지 않는다
  kept.prefer({"c"}, "");
  kept.seen("a");
  kept.select_none();
  kept.seen("c");
  CHECK(kept.targets() == (std::vector<std::string>{"a"}) && kept.focus() == "a");

  Robots driven(context, dispatcher);  // 저절로 뽑힌 App 도 한 번 몰았으면 남고, 저장한 로봇이 같이 움직이지도 않는다
  driven.prefer({"b", "c"}, "c");
  driven.seen("a");
  driven.commanded();
  driven.seen("b"), driven.seen("c");
  CHECK(driven.targets() == (std::vector<std::string>{"a"}) && driven.focus() == "a");
  Robots both(context, dispatcher);  // two saved: a command to the first keeps the reference there when the saved reference comes
  both.prefer({"b", "c"}, "c");
  both.commanded();  // nobody is there yet: means nothing
  both.seen("b");
  both.commanded();
  both.seen("c");
  CHECK(both.targets() == (std::vector<std::string>{"b", "c"}) && both.focus() == "b");
  Robots one(context, dispatcher);  // "모두 해제": 저장한 둘 가운데 아직 안 붙은 것도 나중에 끼지 않는다
  one.prefer({"b", "c"}, "c");
  one.seen("b");
  one.select_none();
  one.seen("c");
  CHECK(one.targets() == (std::vector<std::string>{"b"}) && one.focus() == "b");
  // 고른 것 = 사람이 만진 것만: 저절로 뽑힌 것 · 저장한 것 · 몰기만 한 것은 아니다
  CHECK(!driven.chosen() && !later.chosen() && chosen.chosen() && kept.chosen() && apps.chosen());

  Robots moved(context, dispatcher);  // ★ 을 대상에서 빼서 옮긴 것도 고른 것이다
  moved.prefer({"b", "c"}, "c");
  moved.seen("a");
  moved.seen("b");
  moved.set_targeted("a", true);
  moved.set_targeted("b", false);
  moved.seen("c");
  CHECK(moved.focus() == "a" && moved.targets() == (std::vector<std::string>{"a", "c"}));
  dispatcher.drain();
}

// App 사이에 구분이 없다: viz · probe 도 로봇처럼 목록 · 대상에 든다
TEST(apps_counts_every_app) {
  srf_engine::Context context;
  QueueDispatcher dispatcher;
  Robots apps(context, dispatcher);
  int changed = 0;
  Connection c = apps.changed.connect([&] { ++changed; });
  apps.seen("viz");
  apps.seen("probe");
  apps.seen("robot1");
  apps.seen("robot1");  // 이미 아는 App: 다시 알리지 않는다
  apps.seen("");        // 이 App 안에서 낸 것은 목록에 없다
  dispatcher.drain();
  CHECK(apps.names() == (std::vector<std::string>{"probe", "robot1", "viz"}));
  CHECK(changed == 3 && apps.last_seen_sec("viz").has_value());
  CHECK(apps.targets() == (std::vector<std::string>{"viz"}) && apps.focus() == "viz");  // 첫 App = 대상 + 기준
}

TEST(apps_last_seen_and_overview_rows) {
  srf_engine::Context context;
  QueueDispatcher dispatcher;
  Robots apps(context, dispatcher);
  MainMenuModel model(context, apps);
  CHECK(model.take_changed());  // 처음은 늘 만든다
  auto rows = model.entries();
  CHECK(rows.size() == 1 && !rows[0].action && rows[0].label().find("No other app") == 0);
  CHECK(!apps.last_seen_sec("pak"));
  apps.seen("pak");
  dispatcher.drain();
  CHECK(model.take_changed() && !model.take_changed());
  const auto now = std::chrono::steady_clock::now();
  CHECK(apps.last_seen_sec("pak", now).value_or(-1) >= 0.0);
  CHECK(apps.last_seen_sec("pak", now + 10s).value_or(0) >= 10.0);
  apps.seen("pa23");
  dispatcher.drain();
  rows = model.entries();
  CHECK(rows.size() == 2);                                // 로봇마다 (모두 보기 없음 — 기준은 늘 하나)
  CHECK(rows[1].label() == "☑ ★ ● pak · just now");          // 처음 붙은 로봇 = 대상 + 기준
  CHECK(rows[0].label() == "☐   ● pa23 · just now");
  rows[0].action();  // Enter = 기준 (대상에도 들어간다)
  CHECK(apps.focus() == "pa23");
  CHECK(rows[0].label() == "☑ ★ ● pa23 · just now" && rows[1].label() == "☑   ● pak · just now");
  const auto lines = model.center_lines({{"SLAM localization", Tone::Good}});
  CHECK(lines[0].text == "Summary" && lines[1].text == "SLAM localization");
}

TEST(rate_steady_stream_and_burst) {
  using namespace std::chrono_literals;
  srf_viz::core::Rate steady;
  const auto t0 = srf_viz::core::Rate::Clock::time_point{} + 10s;
  for (int i = 0; i <= 20; ++i) steady.tick(t0 + i * 100ms);  // 10 Hz
  CHECK(std::abs(steady.hz(t0 + 2000ms) - 10.0) < 0.6);
  srf_viz::core::Rate burst;  // 5 개가 1 µs 사이에 — 몰림은 수십만 Hz 가 아니라 지금까지 걸린 시간으로
  for (int i = 0; i < 5; ++i) burst.tick(t0 + i * 1us);
  CHECK(burst.hz(t0 + 1s) < 5.0);
}
