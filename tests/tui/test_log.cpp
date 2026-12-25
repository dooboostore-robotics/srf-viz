// 로그 화면 시나리오 (TUI): 상태바 경고 칸 → 로그 화면, 수준 거르기, 보는 로봇, 끝 따라가기 · 멈춤.
#include <chrono>
#include <cstdint>
#include <string>
#include <thread>

#include "features/log/tui/log_plugin.hpp"
#include "srf_engine/context.hpp"
#include "srf_engine/log/log.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/net/origin.hpp"
#include "srf_engine/node.hpp"
#include "srf_viz/tui/app.hpp"
#include "srf_viz/tui/testing/tui_driver.hpp"
#include "support/check.hpp"

using namespace srf_viz;
using namespace std::chrono_literals;

namespace {

class AsRobot {
 public:
  AsRobot(std::uint64_t id, const std::string& name) : saved_(srf_engine::net::detail::receiving_origin()) {
    srf_engine::net::detail::remember_app(id, name);
    srf_engine::net::detail::receiving_origin() = id;
  }
  ~AsRobot() { srf_engine::net::detail::receiving_origin() = saved_; }

 private:
  std::uint64_t saved_;
};

void say(srf_engine::Node& node, int level, const std::string& msg) {
  srf_engine::msgs::Log log;
  log.level = static_cast<std::int8_t>(level);
  log.name = "nav";
  log.msg = msg;
  log.file = "/src/planner.cpp";
  log.line = 42;
  node.publish(srf_engine::ROSOUT_TOPIC_NAME, log);
}

template <class Pred>
bool draw_until(tui::TuiDriver& drive, Pred pred, std::chrono::milliseconds limit = 2000ms) {
  const auto end = std::chrono::steady_clock::now() + limit;
  while (std::chrono::steady_clock::now() < end) {
    drive.draw();
    if (pred()) return true;
    std::this_thread::sleep_for(5ms);
  }
  return pred();
}

bool on_screen(tui::TuiDriver& drive, const std::string& text) { return drive.last().find(text) != std::string::npos; }

}  // namespace

TEST(tui_log_alert_cell_opens_log_and_filters) {
  srf_engine::Context context;
  srf_engine::Node robot(context, "robot", {{"node_diagnostics_period", 0.0}});
  tui::App app(context, {.title = "t"});
  app.install(std::make_unique<features::LogTuiPlugin>("l"));
  tui::TuiDriver drive(app, 120, 30);
  CHECK(drive.shows(" l Log"));
  CHECK(!drive.shows("warnings"));
  say(robot, 20, "planner up");
  say(robot, 40, "local boom");
  {
    AsRobot pak(9301, "pak");
    say(robot, 30, "pak slow");
  }
  CHECK(draw_until(drive, [&] { return on_screen(drive, "✗ 1 errors · ⚠ 1 warnings (pak)"); }));
  app.robots().set_focus("");  // pak 이 붙으며 ★ 이 됐다 — ★ 없음 = 모든 App
  // Tab 으로 상태바 → → 로 경고 칸 → Enter
  for (int i = 0; i < 3 && app.window().focus() != tui::Window::Focus::States; ++i) drive.press("tab");
  CHECK(app.window().focus() == tui::Window::Focus::States);
  drive.press("right").press("enter");  // 칸 순서: 보는 로봇 (줄 0) → 경고 (줄 1)
  CHECK(drive.shows("Main › Log (All levels · all robots)"));
  CHECK(drive.shows("INFO  [this app] nav: planner up  planner.cpp:42"));
  CHECK(drive.shows("WARN  [pak] nav: pak slow"));
  CHECK(!drive.shows("✗ 1 errors"));  // 봤다 — 칸이 꺼진다
  drive.press("w");  // 항목 키 = 바로 실행
  CHECK(drive.shows("Main › Log (WARN and above · all robots)"));
  CHECK(!drive.shows("planner up"));
  CHECK(drive.shows("local boom"));
  app.robots().set_focus("pak");
  CHECK(drive.shows("Main › Log (WARN and above · pak)"));
  CHECK(!drive.shows("local boom"));
  CHECK(drive.shows("pak slow"));
  drive.press("e");
  CHECK(drive.shows("Nothing passes the filter"));
}

TEST(tui_log_follows_tail_until_scrolled) {
  srf_engine::Context context;
  srf_engine::Node robot(context, "robot", {{"node_diagnostics_period", 0.0}});
  tui::App app(context, {.title = "t"});
  app.install(std::make_unique<features::LogTuiPlugin>("l"));
  tui::TuiDriver drive(app, 120, 24);
  CHECK(app.window().navigate("log"));
  for (int i = 0; i < 60; ++i) say(robot, 20, "line " + std::to_string(i) + " end");
  CHECK(draw_until(drive, [&] { return on_screen(drive, "line 59 end"); }));
  CHECK(!on_screen(drive, "line 0 end"));
  drive.press("shift+tab");  // 오른쪽 → 가운데 (로그 보기)
  CHECK(app.window().focus() == tui::Window::Focus::Main);
  drive.press("pgup");
  CHECK(drive.shows("paused"));
  say(robot, 20, "line 60 end");
  std::this_thread::sleep_for(30ms);
  CHECK(!drive.shows("line 60 end"));  // 멈춘 동안 따라가지 않는다
  drive.press("end");
  CHECK(drive.shows("line 60 end"));
  CHECK(!drive.shows("paused"));
}
