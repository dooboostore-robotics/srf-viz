// 진단 시나리오 (TUI): 진짜 diagnostics 토픽 → 상태바 진단 칸 → Enter → 진단 화면 · 상세 · 로봇별 묶음 · 보는 로봇 거르기
#include <chrono>
#include <string>
#include <thread>

#include "tui/plugins/diagnostics/diagnostics_plugin.hpp"
#include "srf_engine/context.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/node.hpp"
#include "srf_viz/tui/app.hpp"
#include "srf_viz/tui/testing/tui_driver.hpp"
#include "support/check.hpp"

using namespace srf_viz;
using namespace std::chrono_literals;
namespace msgs = srf_engine::msgs;

namespace {

msgs::DiagnosticStatus status(const std::string& name, int level, const std::string& message, msgs::KeyValue value) {
  msgs::DiagnosticStatus s;
  s.name = name;
  s.level = static_cast<std::int8_t>(level);
  s.message = message;
  s.hardware_id = "hw-" + name;
  s.values = {std::move(value)};
  return s;
}

bool wait_shows(tui::TuiDriver& drive, const std::string& text) {
  for (int i = 0; i < 200; ++i) {
    if (drive.shows(text)) return true;
    std::this_thread::sleep_for(10ms);
  }
  return false;
}

}  // namespace

TEST(tui_diagnostics_state_cell_opens_page_with_detail) {
  srf_engine::Context context;
  tui::App app(context, {.title = "t"});
  app.install(std::make_unique<features::DiagnosticsTuiPlugin>());
  tui::TuiDriver drive(app, 120, 34);
  CHECK(drive.shows(" h Diagnostics"));
  CHECK(drive.shows("Diagnostics -"));

  srf_engine::Node robot(context, "robot", {{"node_diagnostics_period", 0.0}});
  msgs::DiagnosticArray array;
  array.status = {status("battery", 0, "충분", {"voltage", "12.1"}), status("lidar", 1, "느림", {"hz", "4.0"})};
  robot.publish(srf_engine::DIAGNOSTICS_TOPIC_NAME, array);
  CHECK(wait_shows(drive, "Diagnostics: 1 warnings"));

  drive.press("tab").press("tab");  // 탭 줄 → 상태바 → 진단 칸 → Enter
  CHECK(app.window().focus() == tui::Window::Focus::States);
  drive.press("enter");
  CHECK(drive.shows("Main › Diagnostics"));
  CHECK(drive.shows("OK    battery — 충분"));
  CHECK(drive.shows("WARN  lidar — 느림"));
  CHECK(drive.shows("no overall state"));
  CHECK(drive.shows("voltage = 12.1"));  // 첫 줄 상세
  CHECK(drive.shows("hardware_id: hw-battery"));
  drive.press("down");
  CHECK(drive.shows("hz = 4.0"));
  CHECK(!drive.shows("voltage = 12.1"));
  drive.press("enter");  // 상세 결과창
  CHECK(drive.shows("Diagnostics · lidar"));
  drive.press("esc");
  CHECK(!drive.shows("Diagnostics · lidar"));
  CHECK(drive.shows("hz = 4.0"));  // 다시 만들어도 고른 줄을 지킨다

  // 노드가 하나 더 (같은 App) — 놓치지 않고 합쳐진다
  srf_engine::Node second(context, "second", {{"node_diagnostics_period", 0.0}});
  msgs::DiagnosticArray more;
  more.status = {status("motor", 2, "과열", {"temp", "91"})};
  second.publish(srf_engine::DIAGNOSTICS_TOPIC_NAME, more);
  CHECK(wait_shows(drive, "ERROR motor — 과열"));
  CHECK(drive.shows("Diagnostics: 1 errors · 1 warnings"));
  CHECK(drive.shows("hz = 4.0"));
}

TEST(tui_diagnostics_groups_by_robot_and_follows_focus) {
  srf_engine::Context context;
  tui::App app(context, {.title = "t"});
  app.install(std::make_unique<features::DiagnosticsTuiPlugin>());
  tui::TuiDriver drive(app, 120, 34);
  auto& raw = app.store().topic<msgs::DiagnosticArray>(srf_engine::DIAGNOSTICS_TOPIC_NAME);
  msgs::DiagnosticArray pak;
  pak.status = {status("motor", 0, "pak 모터", {"rpm", "100"})};
  msgs::DiagnosticArray pa23;
  pa23.status = {status("motor", 2, "pa23 모터", {"rpm", "0"})};
  raw.accept("pak", pak);  // 원격 로봇 둘 (Store 의 구독 콜백이 출처를 붙여 넣는 것과 같다)
  raw.accept("pa23", pa23);
  // agg · toplevel 은 pak 만
  msgs::DiagnosticArray agg;
  agg.status = {status("/Base", 0, "", {"n", "1"}), status("/Base/motor", 0, "pak 모터", {"rpm", "100"})};
  app.store().topic<msgs::DiagnosticArray>(srf_engine::DIAGNOSTICS_AGG_TOPIC_NAME).accept("pak", agg);
  app.store().topic<msgs::DiagnosticStatus>(srf_engine::DIAGNOSTICS_TOPLEVEL_STATE_TOPIC_NAME).accept("pak", status("top", 0, "", {"", ""}));
  CHECK(app.window().navigate("diagnostics"));
  CHECK(wait_shows(drive, "── pak ──"));  // 화면은 다음 tick 에 새 진단을 반영한다
  CHECK(drive.shows("── pa23 ──"));
  CHECK(drive.shows("ERROR motor — pa23 모터"));
  CHECK(drive.shows("OK    Base"));
  CHECK(drive.shows("  OK    motor — pak 모터"));  // agg 그룹 안 = 들여쓰기
  CHECK(drive.shows("pak: Overall OK · agg"));
  CHECK(drive.shows("pa23: no overall state (no diagnostic_aggregator) · collected here"));
  CHECK(drive.shows("Diagnostics: 1 errors"));

  app.robots().set_focus("pak");  // 대상 → 그 로봇 것만
  CHECK(!drive.shows("pa23 모터"));
  CHECK(drive.shows("── pak ──"));
  CHECK(drive.shows("Diagnostics OK(1)"));  // pak 은 agg — 그룹 요약 줄은 세지 않는다
  app.robots().identify("pak", "00f7d6c3aaaaaaaa");  // "이름#id"
  CHECK(wait_shows(drive, "── pak#00f7d6 ──"));
}
