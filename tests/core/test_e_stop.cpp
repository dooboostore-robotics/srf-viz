// EStopModel: which robots are asked, what a person reads when one is silent, does not answer or has no E-STOP
#include <algorithm>
#include <atomic>
#include <chrono>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "srf_engine/context.hpp"
#include "srf_engine/net/net_peer.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/node.hpp"
#include "srf_engine/qos.hpp"
#include "srf_engine/util/i18n/language.hpp"
#include "srf_viz/core/i18n.hpp"
#include "srf_viz/core/models/e_stop/e_stop_model.hpp"
#include "support/check.hpp"

using namespace srf_viz::core;
using namespace std::chrono_literals;
namespace msgs = srf_engine::msgs;

namespace {

srf_engine::Context::Options options(const std::string& name, std::uint16_t port = 0) {
  srf_engine::Context::Options o;
  o.name = o.network.name = name, o.network.host = "127.0.0.1", o.network.port = port, o.network.announce = false, o.network.security = false;
  return o;
}

struct Robot {
  srf_engine::Context context;
  srf_engine::Node node;
  std::atomic<bool> on{false}, hold{false}, answers{true}, commanded{false};
  std::atomic<int> presses{0};
  explicit Robot(const std::string& name, bool with_e_stop = true, std::uint16_t port = 0) : context(options(name, port)), node(context, "e_stop") {
    if (with_e_stop) add_e_stop();
  }
  std::uint16_t port() const { return context.peer_network()->port(); }
  std::string press_name() const { return context.name() + "-" + std::to_string(presses); }
  void add_e_stop() {
    node.create_service<msgs::String, msgs::TriggerResponse>("hardware/e_stop_trigger", [this](const msgs::String& level) {
      if (!answers) throw std::runtime_error("broken");
      hold = level.data == "1" && (!on || hold);
      ++presses, on = true;
      return msgs::TriggerResponse{true, ""};
    });
    node.create_service<msgs::String, msgs::TriggerResponse>("hardware/e_stop_reset", [this](const msgs::String& press) {
      if (!answers) throw std::runtime_error("broken");
      if (press.data != press_name()) return msgs::TriggerResponse{false, "E-STOP was pressed again"};
      if (commanded) return msgs::TriggerResponse{false, "still commanded: arm_joint_command"};
      on = false;
      return msgs::TriggerResponse{true, ""};
    });
    node.create_timer(0.1, [this] { node.publish("hardware/e_stop_press", msgs::String{press_name()}, srf_engine::QOS_LATCHED), node.publish("hardware/e_stop_level", msgs::String{on ? hold ? "1" : "0" : ""}, srf_engine::QOS_LATCHED); });
  }
};

// The person has seen the press before the reset
void reset(EStopModel& model, const std::string& name, const Robot& robot);

template <class Done>
bool wait_for(Done done) {
  for (int i = 0; i < 600; ++i) {
    if (done()) return true;
    std::this_thread::sleep_for(10ms);
  }
  return false;
}

EStopModel::Row row(EStopModel& model, const std::string& name, EStopModel::Clock::time_point now = EStopModel::Clock::now()) {
  for (const auto& one : model.rows(now))
    if (one.label.rfind(name, 0) == 0) return one;
  return {};
}

// The apps that have an E-STOP
std::ptrdiff_t robots(EStopModel& model) {
  const auto rows = model.rows();
  return std::count_if(rows.begin(), rows.end(), [](const auto& one) { return !one.none; });
}

void press(EStopModel& model, const std::string& name) { CHECK(model.press(row(model, name).id)); }

void reset(EStopModel& model, const std::string& name, const Robot& robot) {
  CHECK(wait_for([&] { return row(model, name).press == robot.press_name(); }));
  const auto seen = row(model, name);
  model.reset(seen.id, seen.press);
}

}  // namespace

TEST(e_stop_model_asks_the_chosen_robots_and_tells_the_truth) {
  auto pak = std::make_unique<Robot>("pak");
  const std::uint16_t place = pak->port();
  Robot pa23("pa23"), drone("drone", false), other_viewer("viz2", false);
  drone.node.subscribe<msgs::Twist>("cmd_vel", [](const msgs::Twist&) {});
  drone.node.publish("odom", msgs::Odometry{});
  other_viewer.node.subscribe<msgs::Twist>("cmd_vel", [](const msgs::Twist&) {});  // looks at what drives a robot, is none
  auto viewer = options("viz");
  for (const auto port : {place, pa23.port(), drone.port(), other_viewer.port()}) viewer.network.add_server("127.0.0.1", port);
  srf_engine::Context viz(viewer);
  EStopModel model(viz);
  // A recording that is played publishes the topic too, but it is not a robot
  viz.topics().publish("hardware/e_stop_level", msgs::String{"0"}, srf_engine::QOS_LATCHED);
  CHECK(wait_for([&] { return row(model, "pak").text == "off" && row(model, "pa23").text == "off"; }));
  CHECK(robots(model) == 2);

  CHECK(!model.press(drone.context.id()) && !model.press(0) && !model.reset(drone.context.id(), "x"));  // the caller hears that nothing went out
  press(model, "pak");
  CHECK(wait_for([&] { return row(model, "pak").on ; }));
  CHECK(pak->on && !pa23.on);
  CHECK(robots(model) == 2);  // not the drone
  CHECK(row(model, "pak").resettable && !row(model, "pa23").resettable);

  CHECK(EStopModel::what_it_stops(model.rows()).find("drone") == std::string::npos);
  const auto line = [&](const char* name) { return EStopModel::cell(model.rows(), name); };
  CHECK(wait_for([&] { return line("drone").text.empty() && line("drone").tooltip == "No E-STOP"; }) && line("drone").ids.empty());
  CHECK(line("new").ids.empty() && line("new").text == "not known yet");  // just attached: nobody has said that it has none
  CHECK(line("pak").ids.size() == 1 && line("pak").text == "no torque" && line("pak").reset == pak->context.id());
  CHECK(line("pa23").ids == std::vector{pa23.context.id()} && line("pa23").text.empty() && line("pa23").reset == 0);

  model.press_all();
  CHECK(wait_for([&] { return row(model, "pak").on && row(model, "pa23").on; }));
  EStopModel elsewhere(viz);  // a viewer that did not press tells the same
  CHECK(wait_for([&] { return row(elsewhere, "pak").on && row(elsewhere, "pa23").on; }));
  reset(model, "pa23", pa23);  // each robot has its own name for the press
  CHECK(wait_for([&] { return !pa23.on && row(model, "pa23").text == "off"; }));
  CHECK(pak->on);

  pa23.answers = false;
  press(model, "pa23");
  CHECK(wait_for([&] { return row(model, "pa23").text.rfind("no answer", 0) == 0; }));
  CHECK(row(model, "pa23").alarm && !row(model, "pa23").on);

  pak.reset();  // the power is cut: not "off", and not "on" either
  CHECK(wait_for([&] { return row(model, "pak").unknown; }));
  CHECK(wait_for([&] { return row(model, "pak").text.rfind("unknown (last: on, ", 0) == 0; }));
  CHECK(row(model, "pak").alarm && !row(model, "pak").on);
  (void)model.rows(EStopModel::Clock::now() + 11s);  // the press on all is over: it would stop the new one, as it should
  pak = std::make_unique<Robot>("pak", true, place);  // the power is back: one row, and it says what the robot says now
  CHECK(wait_for([&] { return row(model, "pak").text == "off"; }));
  std::this_thread::sleep_for(500ms);
  CHECK(row(model, "pak").text == "off" && !pak->on);
  const auto rows = model.rows();
  CHECK(std::count_if(rows.begin(), rows.end(), [](const auto& one) { return one.name == "pak"; }) == 1);
}

// Two robots with one name: a press is for one app. Where a list has one line per name (Qt, terminal), that line is for both
TEST(e_stop_model_two_robots_with_one_name) {
  Robot one("pak"), two("pak");
  auto viewer = options("viz");
  for (const auto port : {one.port(), two.port()}) viewer.network.add_server("127.0.0.1", port);
  srf_engine::Context viz(viewer);
  EStopModel model(viz);
  const std::string tag_one = srf_engine::net::app_tag("pak", one.context.id()), tag_two = srf_engine::net::app_tag("pak", two.context.id());
  CHECK(wait_for([&] { return row(model, tag_one).text == "off" && row(model, tag_two).text == "off"; }));
  press(model, tag_one);
  CHECK(wait_for([&] { return row(model, tag_one).on; }));
  std::this_thread::sleep_for(300ms);
  CHECK(!two.on);
  reset(model, tag_one, one);
  CHECK(wait_for([&] { return row(model, tag_one).text == "off"; }));
  const auto line = EStopModel::cell(model.rows(), "pak");
  CHECK(line.ids.size() == 2 && line.tooltip.find(tag_one) != std::string::npos && line.tooltip.find(tag_two) != std::string::npos);
  for (const auto id : line.ids) CHECK(model.press(id));
  CHECK(wait_for([&] { return row(model, tag_one).on && row(model, tag_two).on; }));
  reset(model, tag_one, one);
  CHECK(wait_for([&] { return row(model, tag_one).text == "off"; }));
  std::this_thread::sleep_for(300ms);
  CHECK(!one.on && two.on);
}

// E-PAUSE is the same stop with another number: its own button is lit, and it does not take the place of an E-STOP
TEST(e_stop_model_e_pause_keeps_the_torque) {
  Robot pak("pak");
  auto viewer = options("viz", 0);
  viewer.network.add_server("127.0.0.1", pak.port());
  srf_engine::Context viz(viewer);
  EStopModel model(viz);
  using EStop = EStopModel::EStop;
  const auto line = [&] { return EStopModel::cell(model.rows(), "pak"); };
  CHECK(wait_for([&] { return row(model, "pak").text == "off"; }) && !line().on);
  CHECK(model.press(pak.context.id(), EStop::HoldTorque));
  CHECK(wait_for([&] { return line().on == EStop::HoldTorque && line().text == "paused"; }) && line().reset == pak.context.id());
  model.press_all();
  CHECK(wait_for([&] { return line().on == EStop::ReleaseTorque && line().text == "no torque"; }));
  model.press_all(EStop::HoldTorque);
  CHECK(wait_for([&] { return pak.presses == 3; }) && !pak.hold);
}

// Pressed E-STOP, then E-PAUSE, while the app starts again: it gets both, so it ends without torque
TEST(e_stop_model_e_pause_does_not_replace_a_waiting_e_stop) {
  Robot pak("pak", false);
  auto viewer = options("viz", 0);
  viewer.network.add_server("127.0.0.1", pak.port());
  srf_engine::Context viz(viewer);
  EStopModel model(viz);
  CHECK(wait_for([&] { return viz.peer_network()->peers().size() == 1; }));
  model.press_all(), model.press_all(EStopModel::EStop::HoldTorque);
  pak.add_e_stop();
  CHECK(wait_for([&] { model.tick(); return pak.presses == 2; }) && pak.on && !pak.hold);
}

// The app of the robot is killed and started again, and the press still names the old one: the new one stops, or the screen says that it did not
TEST(e_stop_model_press_right_after_a_restart_is_not_lost) {
  for (const bool all : {false, true})
  for (const auto pause : {0ms, 100ms, 300ms, 1000ms}) {
    auto pak = std::make_unique<Robot>("pak");
    const std::uint16_t place = pak->port();
    auto viewer = options("viz");
    viewer.network.add_server("127.0.0.1", place);
    srf_engine::Context viz(viewer);
    EStopModel model(viz);
    CHECK(wait_for([&] { return row(model, "pak").text == "off"; }));
    const std::uint64_t old = pak->context.id();  // the line that the person still sees
    pak.reset();
    pak = std::make_unique<Robot>("pak", true, place);
    std::this_thread::sleep_for(pause);
    if (all) model.press_all();
    else CHECK(model.press(old));
    const auto said = [&] {
      const auto rows = model.rows();
      return std::any_of(rows.begin(), rows.end(), [](const auto& one) { return one.text.rfind("no answer", 0) == 0; });
    };
    CHECK(wait_for([&] { return pak->on || said(); }));
    std::this_thread::sleep_for(2500ms);  // the new one is there and tells its state: the word about the old one stays
    CHECK(pak->on || said());
  }
}

// Pressed while the app of the robot is still starting: it stops as soon as it can
TEST(e_stop_model_press_waits_for_a_robot_that_is_starting) {
  Robot pak("pak", false);
  pak.node.subscribe<msgs::Twist>("cmd_vel", [](const msgs::Twist&) {});
  pak.node.publish("odom", msgs::Odometry{});
  auto viewer = options("viz");
  viewer.network.add_server("127.0.0.1", pak.port());
  srf_engine::Context viz(viewer);
  EStopModel model(viz);
  CHECK(wait_for([&] { return viz.peer_network()->peers().size() == 1; }));
  model.press_all();
  CHECK(robots(model) == 0);
  pak.add_e_stop();
  CHECK(wait_for([&] { model.tick(); return pak.on.load(); }));  // the list may be closed
}

// The same, but the app takes longer than the screen says "not stopped": nothing stops it later out of the blue
TEST(e_stop_model_forgets_an_old_press) {
  Robot pak("pak", false);
  auto viewer = options("viz");
  viewer.network.add_server("127.0.0.1", pak.port());
  srf_engine::Context viz(viewer);
  EStopModel model(viz);
  CHECK(wait_for([&] { return viz.peer_network()->peers().size() == 1; }));
  model.press_all();
  pak.add_e_stop();
  CHECK(wait_for([&] { return viz.services().owners("hardware/e_stop_trigger").size() == 1; }));
  (void)model.rows(EStopModel::Clock::now() + 11s);
  std::this_thread::sleep_for(300ms);
  CHECK(!pak.on && !row(model, "pak").on);
}

// A robot that this viewer only hears of through another one: it has an E-STOP, so the screen must not say that it has none
TEST(e_stop_model_names_a_robot_out_of_reach) {
  Robot pak("pak");
  auto beyond = options("pa23");
  beyond.network.add_server("127.0.0.1", pak.port());
  srf_engine::Context pa23(beyond);
  srf_engine::Node node(pa23, "e_stop");
  node.create_service<msgs::String, msgs::TriggerResponse>("hardware/e_stop_trigger", [](const msgs::String&) { return msgs::TriggerResponse{true, ""}; });
  node.subscribe<msgs::Twist>("cmd_vel", [](const msgs::Twist&) {});
  node.publish("odom", msgs::Odometry{});
  auto viewer = options("viz");
  viewer.network.add_server("127.0.0.1", pak.port());
  srf_engine::Context viz(viewer);
  EStopModel model(viz);
  CHECK(wait_for([&] { return row(model, "pak").text == "off"; }));
  press(model, "pak");
  CHECK(wait_for([&] { return row(model, "pak").on && row(model, "pa23").text == "unknown: this viewer is not connected to it"; }));
  srf_engine::Node broken(viz, "broken");  // it does not say what it has: also not "none"
  broken.create_service<msgs::Empty, msgs::String>("srf/apps/00000000000000ab", [](const msgs::Empty&) -> msgs::String { throw std::runtime_error("busy"); });
  CHECK(wait_for([&] {
    for (const auto& one : model.rows())
      if (one.id == 0xab) return one.text == "unknown" && !one.reachable;
    return false;
  }));
  const auto line = EStopModel::cell(model.rows(), "pa23");
  CHECK(line.ids.empty() && line.text == line.tooltip && line.text == "unknown: this viewer is not connected to it");
}

// The window closes: the question to an app that does not answer is dropped, a press that just went out is not
TEST(e_stop_model_closes_at_once_and_keeps_the_press) {
  std::atomic<bool> busy{false}, release{false};
  Robot pak("pak"), stuck("stuck", false);
  auto slow = stuck.context.services().create_service<msgs::Empty, msgs::Empty>("slow", [&](const msgs::Empty&) {  // the other requests to this app wait behind it
    for (busy = true; !release;) std::this_thread::sleep_for(5ms);
    return msgs::Empty{};
  });
  auto viewer = options("viz");
  for (const auto port : {pak.port(), stuck.port()}) viewer.network.add_server("127.0.0.1", port);
  srf_engine::Context viz(viewer);
  CHECK(wait_for([&] { return viz.services().owners("slow").size() == 1; }));
  std::thread caller([&] { try { (void)viz.services().call<msgs::Empty, msgs::Empty>("slow", {}); } catch (const std::exception&) {} });
  CHECK(wait_for([&] { return busy.load(); }));
  auto model = std::make_unique<EStopModel>(viz);
  CHECK(wait_for([&] { return row(*model, "pak").text == "off"; }));
  std::this_thread::sleep_for(200ms);
  CHECK(EStopModel::cell(model->rows(), "stuck").text == "not known yet");
  press(*model, "pak");
  const auto begin = EStopModel::Clock::now();
  model.reset();
  CHECK(EStopModel::Clock::now() - begin < 1s);
  CHECK(pak.on);
  release = true;
  caller.join();
}

// Pressed, reset, and the app is started again within the 10 s: the old press is over
TEST(e_stop_model_press_ends_with_the_reset) {
  auto pak = std::make_unique<Robot>("pak");
  const std::uint16_t place = pak->port();
  auto viewer = options("viz");
  viewer.network.add_server("127.0.0.1", place);
  srf_engine::Context viz(viewer);
  EStopModel model(viz);
  CHECK(wait_for([&] { return row(model, "pak").text == "off"; }));
  press(model, "pak");
  CHECK(wait_for([&] { return row(model, "pak").on; }));
  reset(model, "pak", *pak);
  CHECK(wait_for([&] { return row(model, "pak").text == "off"; }));
  const std::uint64_t old = pak->context.id();
  pak.reset();
  pak = std::make_unique<Robot>("pak", true, place);
  CHECK(wait_for([&] { const auto now = row(model, "pak"); return now.id != 0 && now.id != old && now.text == "off"; }));
  std::this_thread::sleep_for(300ms);
  CHECK(pak->presses == 0);
}

// The viewer closes while states come in: no callback runs on in a model that is gone (told by AddressSanitizer)
TEST(e_stop_model_goes_while_states_come) {
  srf_engine::Context viz(options("viz", 0));
  std::atomic<bool> stop{false};
  std::thread states([&] { while (!stop) viz.topics().publish("hardware/e_stop_level", msgs::String{"0"}); });
  for (int i = 0; i < 300; ++i) EStopModel model(viz);
  stop = true, states.join();
}

// What the robot answers to a refused reset is shown in the language of the screen
TEST(e_stop_model_translates_the_answer_of_the_robot) {
  Robot pak("pak");
  auto viewer = options("viz");
  viewer.network.add_server("127.0.0.1", pak.port());
  srf_engine::Context viz(viewer);
  EStopModel model(viz);
  CHECK(wait_for([&] { return row(model, "pak").text == "off"; }));
  press(model, "pak");
  CHECK(wait_for([&] { return row(model, "pak").on; }));
  srf_viz::i18n::set_language("ko");
  CHECK(wait_for([&] { return row(model, "pak").press == pak.press_name(); }));
  const auto seen = row(model, "pak");
  press(model, "pak");  // somebody presses again before the reset arrives
  CHECK(wait_for([&] { return pak.presses == 2 && row(model, "pak").text == "토크 풀림"; }));
  model.reset(seen.id, seen.press);
  CHECK(wait_for([&] { return row(model, "pak").text == "그사이 E-STOP이 다시 눌렸다"; }));
  CHECK(pak.on);
  pak.commanded = true;
  CHECK(wait_for([&] { return row(model, "pak").press == pak.press_name(); }));
  model.reset(seen.id, pak.press_name());
  CHECK(wait_for([&] { return row(model, "pak").text == "아직 명령이 들어온다: arm_joint_command. 손을 떼고 2초 뒤 다시 푸세요"; }));
  CHECK(pak.on);
  srf_viz::i18n::set_language("en");
}

// One robot that takes long does not hold up the others
TEST(e_stop_model_does_not_wait_for_a_slow_robot) {
  Robot one("one"), two("two");
  srf_engine::Context stuck(options("a_stuck"));
  auto blocked = stuck.services().create_service<msgs::String, msgs::TriggerResponse>("hardware/e_stop_trigger", [](const msgs::String&) {
    std::this_thread::sleep_for(1500ms);
    return msgs::TriggerResponse{true, ""};
  });
  auto viewer = options("viz");
  for (const auto port : {one.port(), two.port(), stuck.peer_network()->port()}) viewer.network.add_server("127.0.0.1", port);
  srf_engine::Context viz(viewer);
  EStopModel model(viz);
  CHECK(wait_for([&] { return robots(model) == 3; }));
  const auto start = EStopModel::Clock::now();
  model.press_all();
  CHECK(wait_for([&] { return one.on && two.on; }));
  CHECK(EStopModel::Clock::now() - start < 1s);
  CHECK(row(model, "a_stuck").text == "stopping…");
}
