// 토픽 화면 시나리오 (TUI): 목록 → 고르기 → 로봇별 빈도 · JSON, 코덱 없음 · JSON 없음 · 화면을 닫으면 구독 끝.
#include <chrono>
#include <cstdint>
#include <string>
#include <thread>

#include "tui/plugins/topics/topics_plugin.hpp"
#include "srf_engine/context.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/net/topic_codec.hpp"
#include "srf_engine/node.hpp"
#include "srf_engine/time/simulated_time_source.hpp"
#include "srf_viz/core/models/topics/topic_probe.hpp"
#include "srf_viz/tui/app.hpp"
#include "srf_viz/tui/testing/tui_driver.hpp"
#include "support/check.hpp"

namespace topics_test {
struct NoCodec {
  int value = 0;
};
struct NoJson {
  int value = 0;
};
}  // namespace topics_test
SRF_MESSAGE_NAME(topics_test::NoCodec, "topics_test/NoCodec")
SRF_MESSAGE_NAME(topics_test::NoJson, "topics_test/NoJson")

using namespace srf_viz;
using namespace std::chrono_literals;

namespace {

class AsApp {
 public:
  AsApp(std::uint64_t id, const std::string& name) : saved_(srf_engine::net::detail::receiving_origin()) {
    srf_engine::net::detail::remember_app(id, name);
    srf_engine::net::detail::receiving_origin() = id;
  }
  ~AsApp() { srf_engine::net::detail::receiving_origin() = saved_; }

 private:
  std::uint64_t saved_;
};

srf_engine::msgs::Twist twist(double x) {
  srf_engine::msgs::Twist t;
  t.linear.x = x;
  return t;
}

// 조건이 맞을 때까지 화면을 다시 그린다 (tick 이 dispatcher 를 돌린다)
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

// 왼쪽 칸에 "○ cmd_vel" 만 있나 (빈도 없이 바로 칸막이 — 시험 화면 글에는 빈칸이 안 나온다)
bool off(const std::string& screen) { return screen.find("○ cmd_vel│") != std::string::npos; }

std::size_t subscribers(srf_engine::Context& context, const std::string& name) {
  for (const auto& info : context.topics().topic_info()) {
    if (info.topic == name) return info.subscribers;
  }
  return 0;
}

}  // namespace

TEST(tui_topics_lists_picks_and_shows_per_app) {
  srf_engine::Context context;
  srf_engine::Node other(context, "robot", {{"node_diagnostics_period", 0.0}});
  other.publish("cmd_vel", twist(0.5));
  tui::App app(context, {.title = "t"});
  app.install(std::make_unique<features::TopicsTuiPlugin>("t"));
  tui::TuiDriver drive(app, 120, 40);
  CHECK(drive.shows(" Topics"));
  drive.open_tab("t");
  CHECK(drive.shows("Main › Topics"));
  CHECK(drive.shows("1) cmd_vel"));
  CHECK(drive.shows("○ cmd_vel ") && drive.shows("  geometry_msgs/Twist"));
  CHECK(subscribers(context, "cmd_vel") == 0);  // 고르기 전에는 구독하지 않는다
  drive.press("1").press("enter");
  CHECK(drive.shows("Waiting for a message"));
  CHECK(subscribers(context, "cmd_vel") == 1);
  other.publish("cmd_vel", twist(0.25));
  CHECK(draw_until(drive, [&] { return drive.last().find("last message from this app") != std::string::npos; }));
  CHECK(drive.shows("● this app"));
  CHECK(drive.shows("1 messages"));  CHECK(drive.shows("\"linear\": {"));
  CHECK(drive.shows("\"x\": 0.25"));
  {
    AsApp pak(9201, "pak");
    other.publish("cmd_vel", twist(0.75));
  }
  CHECK(draw_until(drive, [&] { return drive.last().find("● pak") != std::string::npos; }));  // 가장 최근에 보낸 로봇
  CHECK(drive.shows("○ this app"));
  CHECK(drive.shows("― last message from pak ―"));
  CHECK(drive.shows("\"x\": 0.75"));
  std::this_thread::sleep_for(core::TopicProbe::kSampleEvery + 20ms);  // 잴 차례가 오게 (로봇마다 초당 10 번)
  app.robots().set_focus("");  // ★ 없음 = 가장 최근에 보낸 App (pak 이 붙으며 ★ 이 됐다)
  other.publish("cmd_vel", twist(0.125));
  CHECK(draw_until(drive, [&] { return drive.last().find("\"x\": 0.125") != std::string::npos; }));
  app.robots().set_focus("pak");
  CHECK(drive.shows("― last message from pak ―"));  // 보는 로봇 것
  drive.press("esc");
  CHECK(!drive.shows("Main › Topics"));
  CHECK(subscribers(context, "cmd_vel") == 0);  // 화면을 닫으면 구독도 끝
}

TEST(tui_topics_no_codec_and_no_json_states) {
  srf_engine::net::register_topic_type<topics_test::NoJson>(
      231, [](srf_engine::net::RpcWriter& w, const topics_test::NoJson& m) { w.u32(static_cast<std::uint32_t>(m.value)); },
      [](srf_engine::net::RpcReader& r, topics_test::NoJson& m) {
        m.value = static_cast<int>(r.u32());
        return true;
      });
  srf_engine::Context context;
  context.topics().publish("a_no_codec", topics_test::NoCodec{1});
  context.topics().publish("b_no_json", topics_test::NoJson{2});
  tui::App app(context, {.title = "t"});
  app.install(std::make_unique<features::TopicsTuiPlugin>("t"));
  tui::TuiDriver drive(app, 120, 40);
  drive.open_tab("t");
  CHECK(drive.shows("○ a_no_codec ") && drive.shows("  topics_test/NoCodec"));
  drive.press("1").press("enter");
  CHECK(drive.shows("No codec for this type"));
  drive.press("2").press("enter");
  CHECK(drive.shows("b_no_json ●"));
  context.topics().publish("b_no_json", topics_test::NoJson{3});
  CHECK(draw_until(drive, [&] { return drive.last().find("no JSON for this type") != std::string::npos; }));
  CHECK(drive.shows("4 B"));
}

TEST(tui_topics_left_section_opens_topic_in_main) {
  srf_engine::Context context;
  srf_engine::Node other(context, "robot", {{"node_diagnostics_period", 0.0}});
  other.publish("cmd_vel", twist(0.5));
  tui::App app(context, {.title = "t"});
  app.install(std::make_unique<features::TopicsTuiPlugin>("t"));
  tui::TuiDriver drive(app, 160, 40);
  CHECK(draw_until(drive, [&] { return off(drive.last()); }));  // 왼쪽 칸 Topics (구독 안 함 = 이름만)
  CHECK(drive.shows("▾ Topics"));
  drive.press("shift+tab").press("shift+tab");  // 오른쪽 → 가운데 → 왼쪽
  CHECK(app.window().focus() == tui::Window::Focus::Left);
  drive.press("down").press("enter");  // 첫 토픽 → 토픽 탭 + 가운데 큰 보기
  CHECK(drive.shows("Main › Topics"));
  CHECK(draw_until(drive, [&] { return subscribers(context, "cmd_vel") == 1; }));
  CHECK(drive.shows("cmd_vel ●"));
  CHECK(app.window().view() == &app.window().page());  // 가운데 = 토픽 내용
  for (int i = 0; i < 3 && app.window().focus() != tui::Window::Focus::Left; ++i) drive.press("shift+tab");
  drive.press("up").press("enter");  // 머리 줄에서 Enter = 접기 (기억)
  CHECK(drive.shows("▸ Topics"));
  CHECK(!off(drive.draw()));
}

TEST(tui_topics_left_section_space_subscribes_and_shows_hz) {
  srf_engine::Context context;
  srf_engine::Node other(context, "robot", {{"node_diagnostics_period", 0.0}});
  other.publish("cmd_vel", twist(0.5));
  tui::App app(context, {.title = "t"});
  app.install(std::make_unique<features::TopicsTuiPlugin>("t"));
  tui::TuiDriver drive(app, 160, 40);
  CHECK(draw_until(drive, [&] { return off(drive.last()); }));
  drive.press("shift+tab").press("shift+tab").press("down").press("space");  // 첫 토픽에서 Space = 구독 켜기
  CHECK(draw_until(drive, [&] { return subscribers(context, "cmd_vel") == 1; }));
  for (int i = 0; i < 5; ++i) {
    other.publish("cmd_vel", twist(0.5));
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }
  CHECK(draw_until(drive, [&] { return drive.last().find("● cmd_vel ") != std::string::npos && drive.last().find("Hz") != std::string::npos; }));
  CHECK(!drive.shows("Main › Topics"));  // Space 는 열지 않는다
  drive.press("space");  // 다시 Space = 끄기
  CHECK(draw_until(drive, [&] { return subscribers(context, "cmd_vel") == 0; }));
  CHECK(off(drive.draw()));
}

TEST(tui_topics_left_section_groups_and_folds_by_app) {
  srf_engine::Context::Options options;
  options.network.name = "viz";
  options.network.security = false;
  options.network.host = "127.0.0.1";
  options.network.announce = false;
  srf_engine::Context context(options);
  options.network.name = "pak";
  options.network.host.clear();
  options.network.servers = {"127.0.0.1:" + std::to_string(context.peer_network()->port())};
  srf_engine::Context pak(options);
  srf_engine::Node node(pak, "base");
  const auto publisher = node.create_publisher<srf_engine::msgs::Twist>("a_topic");
  tui::App app(context, {.title = "t"});
  app.install(std::make_unique<features::TopicsTuiPlugin>("t"));
  tui::TuiDriver drive(app, 160, 45);
  app.robots().seen("pak");
  CHECK(draw_until(drive, [&] { return drive.last().find("▾ pak") != std::string::npos && drive.last().find("○ a_topic") != std::string::npos; }, 8000ms));
  drive.press("shift+tab").press("shift+tab").press("down").press("enter");  // 머리 줄 "▾ pak#…"
  CHECK(drive.shows("▸ pak"));
  CHECK(!drive.shows("○ a_topic"));
  drive.press("space");
  CHECK(drive.shows("▾ pak") && drive.shows("○ a_topic"));
}

TEST(tui_topics_shows_dropped_age_and_deadline) {
  auto time = std::make_shared<srf_engine::SimulatedTimeSource>(1.0);
  srf_engine::Context::Options options;
  options.time_source = time;
  srf_engine::Context context(options);
  srf_engine::Node other(context, "robot", {{"node_diagnostics_period", 0.0}});
  srf_engine::QoS qos = srf_engine::QOS_LATCHED;
  qos.lifespan = 0.5;
  other.publish("goal", twist(1.0), qos);
  auto first = other.subscribe<srf_engine::msgs::Twist>("goal", [](const srf_engine::msgs::Twist&) {});
  time->advance(1.0);
  auto late = other.subscribe<srf_engine::msgs::Twist>("goal", [](const srf_engine::msgs::Twist&) {}, srf_engine::QOS_LATCHED);  // 지난 값은 안 준다
  tui::App app(context, {.title = "t"});
  app.install(std::make_unique<features::TopicsTuiPlugin>("t"));
  tui::TuiDriver drive(app, 140, 40);
  drive.open_tab("t");
  CHECK(drive.shows("○ goal ") && drive.shows("geometry_msgs/Twist  · received 0 · dropped 1 ("));
}

TEST(tui_topics_shows_publishers_and_subscribers_of_other_apps) {
  srf_engine::Context::Options options;
  options.network.name = "viz";
  options.network.security = false;
  options.network.host = "127.0.0.1";
  options.network.announce = false;
  srf_engine::Context context(options);
  options.network.name = "pak";
  options.network.host.clear();
  options.network.servers = {"127.0.0.1:" + std::to_string(context.peer_network()->port())};
  srf_engine::Context pak(options);
  srf_engine::Node mux(pak, "twist_mux"), nav(pak, "nav");
  auto subscription = mux.subscribe<srf_engine::msgs::Twist>("cmd_vel_teleop", [](const srf_engine::msgs::Twist&) {}, srf_engine::QOS_COMMAND);
  tui::App app(context, {.title = "t"});
  app.install(std::make_unique<features::TopicsTuiPlugin>("t"));
  tui::TuiDriver drive(app, 150, 45);
  nav.publish("cmd_vel_teleop", twist(0.5), srf_engine::QOS_CMD_VEL);
  drive.open_tab("t");
  std::string row;
  CHECK(draw_until(drive, [&] {
    for (int i = 1; i < 30 && row.empty(); ++i) if (drive.last().find(std::to_string(i) + ") cmd_vel_teleop") != std::string::npos) row = std::to_string(i);
    return !row.empty();
  }, 8000ms));
  drive.press(row).press("enter");
  CHECK(draw_until(drive, [&] { return drive.last().find("Subscribers (2)") != std::string::npos; }, 8000ms));  // 로봇의 twist_mux + 이 화면이 내용을 보려고 건 구독
  CHECK(drive.shows("Publishers (1)"));
  CHECK(drive.shows(" · " + srf_engine::net::app_tag("nav", nav.id(), 6) + " · srf_engine::Node"));
  CHECK(drive.shows("depth 1 · volatile · lifespan 0.3 s · deadline none"));
  CHECK(drive.shows(" · twist_mux"));
  CHECK(drive.shows("received 1 · dropped 0 (queue full 0 · late 0)"));
}
