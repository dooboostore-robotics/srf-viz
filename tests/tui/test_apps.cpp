// Apps 시나리오 (TUI): 진짜 srf/apps 토픽 → App 목록 · 카드 → Enter → 상세 (작업 스레드 서비스 · 겹침 !)
#include <chrono>
#include <string>
#include <thread>

#include "tui/plugins/apps/apps_plugin.hpp"
#include "srf_engine/app.hpp"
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

constexpr const char* kPak = "aaaaaaaaaaaaaaaa";
constexpr const char* kPa23 = "bbbbbbbbbbbbbbbb";

std::string report(const std::string& app, const std::string& id, const std::string& peer_app, const std::string& peer_id,
                   const std::string& dir, double rtt) {
  return "{\"app\":\"" + app + "\",\"id\":\"" + id + "\",\"protocol\":3,\"listen\":7400,\"authenticated\":false,\"servers\":[]," +
         "\"links\":[{\"app\":\"" + peer_app + "\",\"id\":\"" + peer_id + "\",\"endpoint\":\"e\",\"dir\":\"" + dir +
         "\",\"rtt_ms\":" + std::to_string(rtt) + ",\"tx_rate\":2048,\"rx_rate\":1024,\"queued\":0,\"queued_bytes\":0,\"dropped\":0}]}";
}

bool wait_shows(tui::TuiDriver& drive, const std::string& text) {
  for (int i = 0; i < 300; ++i) {
    if (drive.shows(text)) return true;
    std::this_thread::sleep_for(10ms);
  }
  return false;
}

}  // namespace

TEST(tui_apps_lists_apps_cards_and_detail_with_overlap) {
  srf_engine::Context context;
  tui::App app(context, {.title = "t"});
  app.install(std::make_unique<features::AppsTuiPlugin>());
  tui::TuiDriver drive(app, 130, 34);
  CHECK(drive.shows(" Apps"));
  drive.open_tab("a");
  CHECK(drive.shows("Main › Apps"));
  CHECK(drive.shows("Nothing on srf/apps yet"));

  srf_engine::Node other(context, "robot", {{"node_diagnostics_period", 0.0}});
  auto s1 = other.create_service<msgs::Empty, msgs::String>(std::string("srf/apps/") + kPak, [](const msgs::Empty&) {
    return msgs::String{R"({"app":"pak","publishes":["cmd_vel","odom"],"subscribes":["scan"],"services":["map_save"]})"};
  });
  auto s2 = other.create_service<msgs::Empty, msgs::String>(std::string("srf/apps/") + kPa23, [](const msgs::Empty&) {
    return msgs::String{R"({"app":"pa23","publishes":["cmd_vel"],"subscribes":[],"services":[]})"};
  });
  other.publish("srf/apps", msgs::String{report("pak", kPak, "pa23", kPa23, "out", 12.0)});
  other.publish("srf/apps", msgs::String{report("pa23", kPa23, "pak", kPak, "in", 150.0)});
  CHECK(wait_shows(drive, "Apps: 2 · targets: ★ "));  // srf/apps 로 알린 App 도 대상이 된다 (구분 없음 — 첫 App 이 ★)
  CHECK(drive.shows("1) ● pa23#bbbbbb · just now"));
  CHECK(drive.shows("● pak#aaaaaa · just now"));  // 왼쪽 칸 Apps 묶음
  CHECK(drive.shows("▾ Apps"));
  CHECK(drive.shows("2) ● pak#aaaaaa · just now"));
  CHECK(drive.shows("← pak#aaaaaa  ") && drive.shows("  150ms  round trip"));  // 고른 카드 (pa23) 의 연결
  CHECK(drive.shows("listens on :7400 · open to anyone · v3"));
  drive.press("2");
  CHECK(drive.shows("→ pa23#bbbbbb  ") && drive.shows("  12ms  round trip"));
  CHECK(drive.shows("↑2.0K/s ↓1.0K/s"));

  app.robots().set_focus("pak");  // ★ 기준 (대상에도)
  CHECK(wait_shows(drive, "pak#aaaaaa · just now ◀ target"));
  CHECK(drive.shows("pak#aaaaaa  ◀ target"));
  CHECK(drive.shows("Targets ★ pak#aaaaaa"));

  drive.press("enter");  // 모든 App: 고르기 창 (★ 기준 · 지도 · 상세)
  CHECK(drive.shows("★ Make reference (also a target)"));
  drive.press("down").press("down").press("enter");  // 상세 — 화면 스레드를 막지 않고 불러온다
  CHECK(drive.shows("Main › Apps › App · pak#aaaaaa"));
  CHECK(wait_shows(drive, "! cmd_vel (also pa23#bbbbbb)"));
  CHECK(drive.shows("Also in other apps: 1"));
  CHECK(drive.shows("  odom"));
  CHECK(drive.shows("Subscribes (1)"));
  CHECK(drive.shows("  map_save"));
  drive.press("esc");
  CHECK(drive.shows("Main › Apps"));
  CHECK(!drive.shows("App · pak#aaaaaa"));
}

TEST(tui_apps_app_target_from_select) {
  srf_engine::Context context;
  tui::App app(context, {.title = "t"});
  app.install(std::make_unique<features::AppsTuiPlugin>());
  tui::TuiDriver drive(app, 130, 34);
  srf_engine::Node other(context, "robot", {{"node_diagnostics_period", 0.0}});
  app.robots().seen("pak");
  app.robots().seen("pa23");
  other.publish("srf/apps", msgs::String{report("pak", kPak, "pa23", kPa23, "out", 12.0)});
  other.publish("srf/apps", msgs::String{report("pa23", kPa23, "pak", kPak, "in", 15.0)});
  CHECK(wait_shows(drive, "Targets ★ pak#aaaaaa"));  // 머리 줄: 처음 들은 App = 대상 + ★
  drive.open_tab("a");
  CHECK(drive.shows("Main › Apps"));
  CHECK(wait_shows(drive, "1) ● pa23#bbbbbb · just now"));
  drive.press("1").press("enter");
  CHECK(drive.shows("★ Make reference (also a target)"));
  drive.press("enter");  // ★ 기준으로
  CHECK(app.robots().focus() == "pa23");
  CHECK(wait_shows(drive, "Targets ★ pa23#bbbbbb +1"));
  CHECK(drive.shows("pa23#bbbbbb · just now ◀ target"));
}

// "나에게 붙여줘": 부탁할 App 고르기 → 그 App 이 이 화면으로 붙어 오고, 붙어 가던 것은 떼어진다. 주소를 적으면 붙지 못한 까닭이 나온다
TEST(tui_apps_asks_an_app_to_connect_here) {
  srf_engine::Context::Options door, mine;
  door.network.name = "pak", door.network.host = "127.0.0.1", door.network.announce = false;
  srf_engine::App pak(nullptr, door);
  mine.network.name = "viz", mine.network.announce = false;
  mine.network.add_server("127.0.0.1", pak.context().peer_network()->port());
  srf_engine::Context viz(mine);
  tui::App app(viz, {.title = "t"});
  app.install(std::make_unique<features::AppsTuiPlugin>());
  tui::TuiDriver drive(app, 130, 34);
  drive.open_tab("a");
  CHECK(wait_shows(drive, "pak#"));
  drive.press("a");
  CHECK(wait_shows(drive, "Which App is asked to connect to this viewer?"));
  CHECK(drive.shows("● 127.0.0.1:") && drive.shows("Type an address…"));
  drive.press("enter");
  CHECK(wait_shows(drive, "connected to this viz (127.0.0.1:"));
  bool came = false;
  for (int i = 0; i < 300 && !came; ++i, std::this_thread::sleep_for(10ms)) {
    const auto links = pak.context().peer_network()->peers();
    came = links.size() == 1 && links[0].endpoint == "127.0.0.1:" + std::to_string(viz.peer_network()->port());
  }
  CHECK(came);
  drive.press("a");
  CHECK(wait_shows(drive, "Which App is asked to connect to this viewer?"));
  drive.press("end").press("enter");  // the last line: other Apps on this network can be above it
  CHECK(wait_shows(drive, "192.168.0.20:9000"));
  drive.type("127.0.0.1:1").press("enter");
  CHECK(wait_shows(drive, "127.0.0.1:1: "));
}

namespace {
class ShiftedTime final : public srf_engine::TimeSource {  // 시스템 시계가 1.2 초 앞선 PC 흉내
 public:
  [[nodiscard]] double now() const override { return system_.now() + 1.2; }
  [[nodiscard]] double monotonic() const override { return system_.monotonic(); }
  [[nodiscard]] bool realtime() const override { return true; }

 private:
  srf_engine::SystemTimeSource system_;
};
}  // namespace

TEST(tui_apps_warns_about_a_clock_that_is_off) {
  srf_engine::Context::Options options;
  options.network.name = "viz";
  options.network.security = false;
  options.network.host = "127.0.0.1";
  options.network.announce = false;
  srf_engine::Context context(options);
  tui::App app(context, {.title = "t"});
  app.install(std::make_unique<features::AppsTuiPlugin>());
  tui::TuiDriver drive(app, 150, 34);
  options.network.name = "pak";
  options.network.host.clear();
  options.network.servers = {"127.0.0.1:" + std::to_string(context.peer_network()->port())};
  options.time_source = std::make_shared<ShiftedTime>();
  srf_engine::Context other(options);
  CHECK(wait_shows(drive, "● pak#"));  // 먼저 목록에 온 뒤에 연다: 알림은 고른 App 의 것이고, 처음 고른 줄은 맨 위다
  drive.open_tab("a");
  bool warned = false;
  for (int i = 0; i < 800 && !warned; ++i) {
    const bool told = drive.shows("The clock is off. Set it with chrony.");
    const double shown = srf_viz::testing::shown_clock(drive.last());
    warned = told && shown > 1.0 && shown < 1.4;
    if (!warned) std::this_thread::sleep_for(10ms);
  }
  CHECK(warned);
  if (!warned) std::printf("보인 화면:\n%s\n", drive.last().c_str());
}
