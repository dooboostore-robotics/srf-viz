// E-STOP in the terminal viewer: ! stops every robot at once, also while a window is open; the window of the targets (t) stops and resets one
#include <atomic>
#include <chrono>
#include <string>
#include <thread>

#include "srf_engine/context.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/node.hpp"
#include "srf_engine/qos.hpp"
#include "srf_engine/util/i18n/language.hpp"
#include "srf_viz/tui/app.hpp"
#include "srf_viz/tui/testing/tui_driver.hpp"
#include "support/check.hpp"

using namespace srf_viz;
using namespace std::chrono_literals;
namespace msgs = srf_engine::msgs;

TEST(tui_e_stop_key_state_and_reset) {
  srf_engine::Context::Options robot_options;
  robot_options.name = robot_options.network.name = "pak";
  robot_options.network.host = "127.0.0.1", robot_options.network.port = 9631, robot_options.network.announce = false, robot_options.network.security = false;
  srf_engine::Context robot_context(robot_options);
  srf_engine::Node robot(robot_context, "robot");
  std::atomic<bool> on{false}, paused{false};
  robot.create_service<msgs::String, msgs::TriggerResponse>("hardware/e_stop_trigger", [&](const msgs::String& level) {
    (level.data == "1" ? paused : on) = true;
    return msgs::TriggerResponse{true, ""};
  });
  std::atomic<bool> named{false}, refuse{true};
  std::atomic<const char*> why{"still ending: drive"};
  robot.create_service<msgs::String, msgs::TriggerResponse>("hardware/e_stop_reset", [&](const msgs::String& press) {
    if (refuse) return msgs::TriggerResponse{false, why.load()};
    on = paused = false, named = press.data == "press-1";
    return msgs::TriggerResponse{true, ""};
  });
  robot.publish("hardware/e_stop_press", msgs::String{"press-1"}, srf_engine::QOS_LATCHED);
  robot.create_timer(0.1, [&] { robot.publish("hardware/e_stop_level", msgs::String{on ? "0" : paused ? "1" : ""}, srf_engine::QOS_LATCHED); });

  srf_engine::Context::Options options;
  options.name = options.network.name = "viz";
  options.network.announce = false, options.network.security = false;
  options.network.add_server("127.0.0.1", 9631);
  srf_engine::Context context(options);
  tui::App app(context, {.title = "t"});
  tui::TuiDriver drive(app, 130, 34);
  const auto shows = [&](const std::string& text) {
    for (int i = 0; i < 500; ++i) {
      if (drive.shows(text)) return true;
      std::this_thread::sleep_for(10ms);
    }
    return false;
  };
  const auto wait_for = [](auto done) {
    for (int i = 0; i < 500 && !done(); ++i) std::this_thread::sleep_for(10ms);
    return done();
  };
  app.robots().seen("pak");
  CHECK(!drive.shows("E-STOP"));  // nothing outside the window while none is on
  drive.press("t");
  CHECK(shows("! E-STOP all") && shows("e E-STOP  "));  // the button of the line, not the help under it
  CHECK(wait_for([&] { return !drive.shows("not known yet"); }));  // until then the button is dim and a press does nothing
  drive.press("e");
  CHECK(shows("[r Reset]"));
  drive.press("e");  // a second press does nothing else
  CHECK(on && drive.shows("Targets: "));
  CHECK(shows("● pak") && shows("no torque"));
  drive.press("r");
  CHECK(shows("still ending: drive"));  // refused: says why, in the language of the reader, and not that it takes commands again
  CHECK(on && !drive.shows("Takes commands again"));
  srf_viz::i18n::set_language("ko");
  CHECK(shows("아직 끝나는 중: drive"));
  why = "still commanded: arm_joint_command, cmd_vel_teleop";
  drive.press("r");
  CHECK(shows("아직 명령이 들어온다:") && shows("arm_joint_command,") && shows("cmd_vel_teleop.") && shows("푸세요"));  // all of it, on more than one line
  srf_viz::i18n::set_language("en");
  refuse = false;
  CHECK(shows("[r Reset]"));
  drive.press("r");
  CHECK(shows("Takes commands again"));
  CHECK(!on && named);
  // E-PAUSE of this line
  drive.press("p");
  CHECK(shows("paused") && shows("[r Reset]") && paused && !on);
  drive.press("r");
  CHECK(wait_for([&] { return !paused; }));
  drive.press("P");
  CHECK(wait_for([&] { return paused.load(); }) && !on);
  CHECK(shows("[r Reset]"));
  drive.press("r");
  CHECK(wait_for([&] { return !paused; }));
  drive.press("esc");
  CHECK(!drive.shows("! E-STOP all"));

  // ! goes before an open window (the teleop window is one), not before a window where text is written
  const auto stopped = [&] {
    for (int i = 0; i < 500 && !on; ++i) std::this_thread::sleep_for(10ms);
    return on.exchange(false);
  };
  drive.press("!");
  CHECK(stopped() && shows("! E-STOP all"));  // what the robots answer is in their lines
  drive.press("!");
  CHECK(stopped());
  drive.press("esc");
  CHECK(!drive.shows("! E-STOP all"));  // one window, not two
  app.ui().select("busy", {"one", "two"}, [](std::optional<std::size_t>) {});
  drive.press("!");
  CHECK(stopped());
  drive.press("esc");
  CHECK(drive.shows("busy") && !drive.shows("! E-STOP all"));
  drive.press("esc");
  std::string written;
  app.ui().input({.title = "name"}, [&](std::optional<std::string> text) { written = text.value_or("-"); });
  drive.press("!").press("enter");
  std::this_thread::sleep_for(300ms);
  CHECK(written == "!" && !on);
}

// Enter takes the targets over, Esc does not, and the lines are new while the window is open
TEST(tui_targets_window_chooses) {
  srf_engine::Context::Options options;
  options.name = options.network.name = "viz";
  options.network.announce = false, options.network.security = false;
  srf_engine::Context context(options);
  tui::App app(context, {.title = "t"});
  tui::TuiDriver drive(app, 130, 34);
  app.robots().seen("pa23"), app.robots().seen("pak");
  app.robots().set_targeted("pa23", true), app.robots().set_targeted("pak", false);
  drive.press("t").press("a").press("esc");
  CHECK(!app.robots().targeted("pak"));
  drive.press("t").press("down").press("space").press("up").press("space");
  app.robots().seen("a_new");
  CHECK(drive.shows("a_new"));
  drive.press("enter");
  CHECK(app.robots().targeted("pak") && !app.robots().targeted("pa23") && !app.robots().targeted("a_new"));
}
