// 화면마다 지금 보이는 것의 표 (값 · 단위 · 상태 · 키 · 고르개). 표현을 바꿔도 여기 있는 것은 하나도 안 빠진다.
//   넓은 창 (160×48) 에서는 바로 보이고, 80×24 에서 접히면 reach 의 키로 볼 수 있어야 한다. 글자로만 찾으니 색 없는 터미널에서도 같은 정보다.
//   SRF_VIZ_SCREENS=DIR 이면 본 화면을 DIR/<이름>.<크기>.txt 로 남긴다.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#include <ftxui/dom/node.hpp>
#include <ftxui/screen/screen.hpp>
#include <ftxui/screen/terminal.hpp>

#include "srf_viz/tui/plugins/default_tui_plugins.hpp"
#include "srf_engine/context.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/node.hpp"
#include "srf_tf/tf_topics.hpp"
#include "srf_viz/core/map/map_scene.hpp"
#include "srf_viz/tui/app.hpp"
#include "srf_viz/tui/plugin_registry.hpp"
#include "srf_viz/tui/style.hpp"
#include "srf_viz/tui/testing/tui_driver.hpp"
#include "support/check.hpp"

using namespace srf_viz;
using namespace std::chrono_literals;
namespace msgs = srf_engine::msgs;

namespace {
using Keys = std::vector<std::string>;

struct Fact {
  const char* what;
  const char* text;  // 화면에 있어야 하는 글
  Keys reach = {};   // 80×24 에서 바로 안 보일 때 보는 법
};

struct ScreenFacts {
  const char* name;
  const char* tab;  // 비면 요약
  Keys open;
  std::vector<Fact> facts;
};

const std::vector<ScreenFacts>& screens() {
  static const std::vector<ScreenFacts> kScreens = {
      {"overview", "", {}, {{"경로", "Main"}, {"연결 상태", "● "}, {"대상 (머리)", "Targets ★ pak#aaaaaa (t)"}, {"진단 요약", "Diagnostics: 1 errors · 1 warnings"}, {"로그 요약", "✗ 1 errors · ⚠ 1 warnings"}, {"고르개: 대상 · 기준", "☑ ★"}, {"고르개: 대상 아님", "☐"}, {"App 의 소식", "just now", {"tab", "right", "right", "right", "right", "right", "right"}},
                             {"탭", " Overview "}, {"탭", " Map "}, {"탭", " Topics "}, {"탭", " Log"}, {"탭", " Diagnostics "}, {"탭", " Apps "}, {"보기 탭", "2D map"}, {"닫은 보기", "+ ▾ ^T"}, {"키 안내", "↑↓ move · Enter run"}, {"키 안내", "? help · q quit"}, {"요약", "Summary"}}},
      {"left", "", {}, {{"왼쪽: App 수", "Apps 2", {"shift+tab", "shift+tab"}}, {"왼쪽: 토픽 묶음", "Topics 7", {"shift+tab", "shift+tab"}}, {"왼쪽: 겹침 묶음", "Displays 5", {"shift+tab", "shift+tab"}}}},
      {"map", "g", {}, {{"경로", "Main › Map"}, {"가운데 좌표", "+ 3.00, 1.50"}, {"축척 · 단위", "cell 0."}, {"따라가기", "following"}, {"도구", "View"}, {"로봇", "●"}, {"겹침 1 (키 · 켜짐)", "1 ● Occupancy map"}, {"겹침 2", "2 ● Laser scan"}, {"겹침 3 (꺼짐)", "3 ○ Origin of"},
                       {"키: 확대", "+) Zoom in"}, {"키: 축소", "-) Zoom out"}, {"키: 모두", "f) Fit"}, {"키: 따라가기", "Follow the app (r)"}, {"키 안내", "↑↓←→ move · +/- zoom · f fit · r follow · digits layers"}}},
      {"topics", "t", {}, {{"토픽 이름", "cmd_vel"}, {"고르는 번호", "1) "}, {"받는지 (안 받음)", "○ "}, {"토픽 수", "Topics: "}, {"형식", "geometry_msgs/Twist"}}},
      {"topic", "t", {"1", "enter"}, {{"이름", "cmd_vel"}, {"형식", "geometry_msgs/Twist"}, {"발행자", "Publishers"}, {"구독자", "Subscribers"}, {"빈도 · 단위", " Hz"}, {"받은 수", " messages", {"]"}}, {"보는 로봇", "● pak#aaaaaa"}, {"마지막 메시지", "last message from pak"}, {"값", "\"x\": 0.25", {"]", "end"}}}},
      {"log", "l", {}, {{"시각", "12.500"}, {"수준", "ERROR"}, {"수준", "WARN"}, {"보낸 로봇", "[pak#aaaaaa]"}, {"노드", "nav"}, {"글", "planner stopped"}, {"글", "planner slow"}, {"자리", "planner.cpp:42", {"]"}}, {"고르개", "d) ● All levels"}, {"고르개", "i) ○ INFO"}, {"고르개", "w) ○ WARN"}, {"고르개", "e) ○ ERROR"}}},
      {"diagnostics", "h", {}, {{"수준 + 이름 + 글", "ERROR motor — too hot"}, {"수준 + 이름 + 글", "WARN  lidar — slow"}, {"수준 + 이름 + 글", "OK    battery — enough"}, {"전체 상태", "no overall state"}, {"항목 수 · 등불", "● ● ●  3"}, {"정상 아닌 수", "not OK: 2"}, {"고른 것: 상태", "State: OK"}, {"고른 것: 글", "Message: enough"}, {"고른 것: 값", "voltage = 12.1"}, {"키", "Enter: details"}}},
      {"apps", "a", {}, {{"App 수", "Apps: 2"}, {"App", "pak#aaaaaa"}, {"App", "pa23#bbbbbb"}, {"대상 표시", "◀"}, {"안 들리는 수", "silent: 0"}, {"소식", "last heard just now"}, {"연결 수", "Connections (1)"}, {"왕복 지연", "150ms"}, {"왕복", "round trip"}, {"합", "3.0K/s"}, {"보낸 양", "↑2.0K/s"}, {"받은 양", "↓1.0K/s"}, {"큐", "queue 3 (10B)"}, {"버림", "dropped 7"}, {"문", "listens on :7400"}, {"보안", "open to anyone"}, {"프로토콜", "v3"}, {"키: 찾기", "f) Find apps"}}},
  };
  return kScreens;
}

// 로봇 pak 에게서 받은 것처럼 낸다
class FromPak {
 public:
  FromPak() : saved_(srf_engine::net::detail::receiving_origin()) {
    srf_engine::net::detail::remember_app(kPak, "pak");
    srf_engine::net::detail::receiving_origin() = kPak;
  }
  ~FromPak() { srf_engine::net::detail::receiving_origin() = saved_; }

 private:
  static constexpr std::uint64_t kPak = 0xaaaaaaaaaaaaaaaaULL;
  std::uint64_t saved_;
};

msgs::DiagnosticStatus status(const std::string& name, int level, const std::string& message, msgs::KeyValue value) {
  msgs::DiagnosticStatus s;
  s.name = name;
  s.level = static_cast<std::int8_t>(level);
  s.message = message;
  s.values = {std::move(value)};
  return s;
}

std::string report(const std::string& app, const std::string& id, const std::string& peer_app, const std::string& peer_id, const std::string& dir, double rtt) {
  return R"({"app":")" + app + R"(","id":")" + id + R"(","protocol":3,"listen":7400,"authenticated":false,"servers":[],"links":[{"app":")" + peer_app + R"(","id":")" + peer_id +
         R"(","endpoint":"e","dir":")" + dir + R"(","rtt_ms":)" + std::to_string(rtt) + R"(,"tx_rate":2048,"rx_rate":1024,"queued":3,"queued_bytes":10,"dropped":7}]})";
}

void publish_all(srf_engine::Node& other) {
  const FromPak from;
  msgs::OccupancyGrid grid;
  grid.info.width = 60;
  grid.info.height = 30;
  grid.info.resolution = 0.1;
  grid.info.origin.orientation.w = 1.0;
  grid.data.assign(1800, 0);
  for (std::size_t x = 0; x < 60; ++x) grid.data[x] = grid.data[29 * 60 + x] = 100;
  other.publish("map", grid, srf_engine::QOS_LATCHED);
  msgs::TransformStamped t;
  t.header.frame_id = "map";
  t.child_frame_id = "base_footprint";
  t.transform.translation.x = 3.0;
  t.transform.translation.y = 1.5;
  t.transform.rotation.w = 1.0;
  msgs::TFMessage tf;
  tf.transforms.push_back(t);
  other.publish(srf_tf::TF_TOPIC_NAME, tf, srf_engine::QOS_TF);
  msgs::DiagnosticArray array;
  array.status = {status("motor", 2, "too hot", {"temp", "91"}), status("lidar", 1, "slow", {"hz", "4.0"}), status("battery", 0, "enough", {"voltage", "12.1"})};
  other.publish(srf_engine::DIAGNOSTICS_TOPIC_NAME, array);
  other.publish("srf/apps", msgs::String{report("pak", "aaaaaaaaaaaaaaaa", "pa23", "bbbbbbbbbbbbbbbb", "out", 12.0)});
  other.publish("srf/apps", msgs::String{report("pa23", "bbbbbbbbbbbbbbbb", "pak", "aaaaaaaaaaaaaaaa", "in", 150.0)});
  msgs::Twist twist;
  twist.linear.x = 0.25;
  other.publish("cmd_vel", twist);
}

void say(srf_engine::Node& node, int level, const std::string& msg) {
  const FromPak from;
  msgs::Log log;
  log.stamp = 12.5;
  log.level = static_cast<std::int8_t>(level);
  log.name = "nav";
  log.msg = msg;
  log.file = "/src/planner.cpp";
  log.line = 42;
  node.publish(srf_engine::ROSOUT_TOPIC_NAME, log);
}

void check_screens(int width, int height) {
  const char* const dir = std::getenv("SRF_VIZ_SCREENS");
  for (const auto& screen : screens()) {
    srf_engine::Context context;
    srf_engine::Node other(context, "robot", {{"node_diagnostics_period", 0.0}});
    // 토픽을 모두 뷰어보다 먼저 낸다: 목록은 2 초마다 다시 보므로, 나중에 내면 시험이 도는 빠르기에 따라 토픽 수가 다르다
    publish_all(other), say(other, 20, "ready");
    tui::App app(context, {.title = "t"});
    tui::PluginRegistry registry;
    features::DefaultTuiPlugins::add_to(registry);
    for (const auto& id : registry.default_ids()) app.install(registry.create(id));
    tui::TuiDriver drive(app, width, height);
    drive.draw();
    publish_all(other);
    say(other, 40, "planner stopped");
    say(other, 30, "planner slow");
    for (int i = 0; i < 40; ++i) {  // 토픽이 다 닿을 때까지 (TF 는 모으는 차례가 있어 거듭 낸다)
      drive.draw();
      publish_all(other);
      std::this_thread::sleep_for(10ms);
    }
    drive.open_tab(screen.tab);
    for (const auto& key : screen.open) drive.press(key);
    for (int i = 0; i < 60; ++i) {
      publish_all(other);
      drive.draw();
      std::this_thread::sleep_for(10ms);
    }
    if (dir != nullptr) std::ofstream(std::string(dir) + "/" + screen.name + "." + std::to_string(width) + "x" + std::to_string(height) + ".txt") << drive.last();
    const std::string first = drive.last();
    for (const auto& fact : screen.facts) {
      bool found = first.find(fact.text) != std::string::npos || drive.last().find(fact.text) != std::string::npos;  // 앞 사실을 보러 연 칸에 이미 있을 수도
      if (!found && width < 160) {
        for (const auto& key : fact.reach) {
          drive.press(key);
          found = found || drive.shows(fact.text);
        }
      }
      if (!found) std::printf("  %s %dx%d: %s \"%s\" 이 안 보인다\n", screen.name, width, height, fact.what, fact.text);
      CHECK(found);
    }
  }
}
}  // namespace

TEST(every_fact_is_on_the_wide_screen) { check_screens(160, 48); }

TEST(every_fact_is_there_without_color) {
  ftxui::Terminal::SetColorSupport(ftxui::Terminal::Color::Palette1);
  check_screens(160, 48);
  ftxui::Terminal::SetColorSupport(ftxui::Terminal::Color::TrueColor);
}

// 왼쪽 칸의 차례는 웹과 같다
TEST(left_sections_are_in_the_order_of_the_web) {
  srf_engine::Context context;
  tui::App app(context, {.title = "t"});
  tui::PluginRegistry registry;
  features::DefaultTuiPlugins::add_to(registry);
  for (const auto& id : registry.default_ids()) app.install(registry.create(id));
  tui::TuiDriver drive(app, 160, 48);
  const std::string screen = drive.draw();
  const auto row = [&](const char* title) { return std::min(screen.find(std::string("▸ ") + title), screen.find(std::string("▾ ") + title)); };
  CHECK(row("Apps") != std::string::npos);
  CHECK(row("Displays") < row("Topics") && row("Topics") < row("Apps"));
}

TEST(every_fact_is_reachable_at_80x24) { check_screens(80, 24); }

// 진짜 지도 화면에서 정사각형 방은 정사각형이다 (글자 칸 = 1:2 이니 글자로는 가로가 두 배)
TEST(a_square_room_is_square_on_the_map_screen) {
  ftxui::Terminal::SetColorSupport(ftxui::Terminal::Color::TrueColor);
  srf_engine::Context context;
  srf_engine::Node other(context, "robot", {{"node_diagnostics_period", 0.0}});
  msgs::OccupancyGrid grid;
  grid.info.width = grid.info.height = 40;
  grid.info.resolution = 0.1;
  grid.info.origin.orientation.w = 1.0;
  grid.data.assign(1600, 0);
  for (std::size_t i = 0; i < 40; ++i) grid.data[i] = grid.data[39 * 40 + i] = grid.data[i * 40] = grid.data[i * 40 + 39] = 100;
  other.publish("map", grid, srf_engine::QOS_LATCHED);
  tui::App app(context, {.title = "t"});
  tui::PluginRegistry registry;
  features::DefaultTuiPlugins::add_to(registry);
  for (const auto& id : registry.default_ids()) app.install(registry.create(id));
  tui::TuiDriver drive(app, 160, 48);
  for (int i = 0; i < 100 && !app.map().layer("map")->bounds(); ++i) {
    drive.draw();
    std::this_thread::sleep_for(10ms);
  }
  drive.open_tab("g").press("f");
  drive.draw();
  ftxui::Screen screen(160, 48);
  ftxui::Render(screen, app.window().render(160, 48));
  const auto black = tui::to_color(core::palette::kOccupied);
  int left = 160, right = -1, top = 48, bottom = -1;
  for (int y = 0; y < 48; ++y) {
    for (int x = 0; x < 160; ++x) {
      const auto& p = screen.PixelAt(x, y);
      if (p.background_color != black && p.foreground_color != black) continue;
      left = std::min(left, x), right = std::max(right, x), top = std::min(top, y), bottom = std::max(bottom, y);
    }
  }
  const double width = right - left + 1, height = bottom - top + 1;
  std::printf("  방: %g × %g 글자\n", width, height);
  CHECK(height > 10 && std::abs(width / (2.0 * height) - 1.0) < 0.1);
}
