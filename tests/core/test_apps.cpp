// Apps 모델: srf/apps 파싱 · 연결 추이 · 멈춤/잊기 · 상세 (작업 스레드 서비스 + 겹침)
#include <unistd.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <thread>

#include "srf_engine/app.hpp"
#include "srf_engine/context.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/net/keys.hpp"
#include "srf_engine/net/origin.hpp"
#include "srf_engine/node.hpp"
#include "srf_engine/util/yaml.hpp"
#include "srf_viz/core/bus.hpp"
#include "srf_viz/core/models/apps/app_detail.hpp"
#include "srf_viz/core/models/apps/app_servers.hpp"
#include "srf_viz/core/models/apps/apps_format.hpp"
#include "srf_viz/core/models/apps/apps_model.hpp"
#include "srf_viz/core/models/apps/link_history.hpp"
#include "srf_viz/core/queue_dispatcher.hpp"
#include "srf_viz/core/robots.hpp"
#include "srf_viz/core/store.hpp"
#include "support/check.hpp"

using namespace srf_viz::core;
using namespace std::chrono_literals;
namespace msgs = srf_engine::msgs;

namespace {

constexpr const char* kPak = "aaaaaaaaaaaaaaaa";
constexpr const char* kPa23 = "bbbbbbbbbbbbbbbb";

std::string report(const std::string& app, const std::string& id, const std::string& peer_app, const std::string& peer_id,
                   const std::string& dir, double rtt, long long dropped) {
  return "{\"app\":\"" + app + "\",\"id\":\"" + id + "\",\"protocol\":3,\"listen\":7400,\"authenticated\":true,\"servers\":[{\"name\":\"leader1\",\"address\":\"10.0.0.2:7400\",\"connect\":true,\"attached\":true}]," +
         "\"links\":[{\"app\":\"" + peer_app + "\",\"id\":\"" + peer_id + "\",\"endpoint\":\"10.0.0.3:7400\",\"dir\":\"" + dir +
         "\",\"rtt_ms\":" + std::to_string(rtt) + ",\"tx_rate\":1024,\"rx_rate\":2048,\"tx_bytes\":1,\"rx_bytes\":2,\"queued\":1," +
         "\"queued_bytes\":512,\"dropped\":" + std::to_string(dropped) + "}]}";
}

template <class Pred>
bool pump_until(QueueDispatcher& dispatcher, Pred pred, std::chrono::milliseconds limit = 3000ms) {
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

TEST(apps_card_parse_and_history) {
  CHECK(!AppCard::parse("not json"));
  CHECK(!AppCard::parse("{\"app\":\"x\"}"));  // id 없음
  auto card = AppCard::parse(report("pak", kPak, "pa23", kPa23, "out", 12.0, 0));
  CHECK(card && card->label() == "pak#aaaaaa" && card->listen == 7400 && card->authenticated && card->servers.size() == 1 && card->servers[0].find("10.0.0.2:7400") != std::string::npos);
  CHECK(card->links.size() == 1 && card->links[0].rtt_ms == 12.0 && card->links[0].queued == 1);

  LinkHistory history;
  history.record(*card);
  history.record(*AppCard::parse(report("pak", kPak, "pa23", kPa23, "out", 30.0, 2)));
  history.record(*AppCard::parse(report("pa23", kPa23, "pak", kPak, "in", 99.0, 9)));  // 받은 쪽 보고는 기록 안 함
  auto in_card = *AppCard::parse(report("pa23", kPa23, "pak", kPak, "in", 30.0, 2));
  history.fill(in_card);  // 받은 쪽 카드도 붙인 쪽 기록을 보인다
  CHECK(in_card.links[0].rtt_history == std::vector<double>({12.0, 30.0}) && in_card.links[0].dropping);
  CHECK(in_card.links[0].rate_history.size() == 2 && in_card.links[0].rate_history[0] == 3072.0);
  history.forget(kPa23);
  in_card.links[0].rtt_history.clear();
  history.fill(in_card);
  CHECK(in_card.links[0].rtt_history.empty());
}

TEST(apps_detail_overlap_rules) {
  std::map<std::string, AppInterfaces> replies;
  replies.emplace(kPak, *AppInterfaces::parse(kPak, R"({"app":"pak","publishes":["scan","rosout","odom"],"subscribes":["cmd_vel"],"services":["map_save"]})"));
  replies.emplace(kPa23, *AppInterfaces::parse(kPa23, R"({"app":"pa23","publishes":["scan","rosout"],"subscribes":[],"services":["map_save"]})"));
  const auto d = AppDetail::compose(kPak, replies);
  CHECK(d.error.empty() && d.publishes.size() == 3 && d.subscribes.size() == 1);
  CHECK(d.shared_topics.size() == 1 && d.shared_topics.at("scan") == std::vector<std::string>({"pa23#bbbbbb"}));  // rosout 은 겹침 아님
  CHECK(d.shared_services.at("map_save") == std::vector<std::string>({"pa23#bbbbbb"}));
  CHECK(AppDetail::compose("cccccccccccccccc", replies).error == "No answer (disconnected)");
  CHECK(AppDetail::compose("cccccccccccccccc", replies, "시간 초과").error == "시간 초과");
  CHECK(!AppInterfaces::parse(kPak, "[1,2"));
}

// 켜진 채로 더한 서버를 설정 파일에 남긴다: 사람이 적은 주석 · 다른 칸은 그대로
TEST(apps_servers_are_kept_in_the_config_file) {
  const auto path = (std::filesystem::temp_directory_path() / ("srf_viz_servers_" + std::to_string(::getpid()) + ".yaml")).string();
  const std::string before = "network:  # mine\n  security: false\n  servers:\n    leader1: {host: 10.0.0.1, port: 9000, connect: true}  # the first\n";
  std::ofstream(path) << before;
  keep_server(path, {"10.0.0.2:9001"});
  srf_engine::net::PeerServer named("10.0.0.3:9000", "srf-key:x");
  named.name = "arm";
  keep_server(path, named);
  auto servers = srf_engine::yaml::load(path)["network"]["servers"];
  CHECK(servers["10.0.0.2:9001"]["host"].as_string() == "10.0.0.2" && servers["10.0.0.2:9001"]["port"].as_int() == 9001 && servers["10.0.0.2:9001"]["connect"].as_bool());
  CHECK(servers["arm"]["public_key"].as_string() == "srf-key:x");
  CHECK(forget_server(path, "10.0.0.2:9001") && forget_server(path, "arm") && !forget_server(path, "arm"));
  std::ifstream file(path);
  CHECK(std::string(std::istreambuf_iterator<char>(file), {}) == before);
  std::filesystem::remove(path);
}

// "나에게 붙어 줘": viz 가 붙어 간 App 이 거꾸로 viz 로 붙어 오고, viz 가 붙어 가던 것은 떼어진다
TEST(apps_are_asked_to_connect_to_the_viz) {
  using namespace srf_engine::net;
  const std::string viz_key = new_secret_key(), app_key = new_secret_key();
  const auto options = [](const char* name, const std::string& key, const char* lets, const std::string& let_key) {
    PeerNetworkOptions out;
    out.name = name, out.host = "127.0.0.1", out.announce = false, out.security = true, out.secret_key = key, out.trust_known_apps = true;
    out.add_client(lets, public_key_of(let_key));
    return out;
  };
  srf_engine::App pak(nullptr, options("pak", app_key, "viz", viz_key));
  auto mine = options("viz", viz_key, "pak", app_key);
  mine.add_server("127.0.0.1", pak.context().peer_network()->port(), public_key_of(app_key));
  srf_engine::App viz(nullptr, mine);
  auto& network = *viz.context().peer_network();
  const auto soon = [](auto done) {
    for (int i = 0; i < 400 && !done(); ++i) std::this_thread::sleep_for(20ms);
    return done();
  };
  const std::string tag = app_tag("pak", pak.context().id(), 16);
  std::string address, why;
  CHECK(soon([&] {  // 막 붙어 서비스 목록이 아직 안 왔을 수 있다
    try { address = ask_to_connect(viz.context(), tag, public_key_of(viz_key)); } catch (const std::exception& error) { why = error.what(); }
    return !address.empty();
  }));
  CHECK(address == "127.0.0.1:" + std::to_string(network.port()));
  CHECK(soon([&] { const auto peers = network.peers(); return peers.size() == 1 && peers[0].name == "pak" && peers[0].endpoint != "127.0.0.1:" + std::to_string(pak.context().peer_network()->port()); }));
  why.clear();
  try { (void)ask_to_connect(viz.context(), tag, public_key_of(viz_key)); } catch (const std::exception& error) { why = error.what(); }
  CHECK(!why.empty());  // 이미 붙어 있다
}

TEST(apps_format_text) {
  CHECK(AppsFormat::bytes(12) == "12B" && AppsFormat::bytes(1536) == "1.5K" && AppsFormat::bytes(3.0 * 1024 * 1024) == "3.0M");
  CHECK(AppsFormat::rtt(-1) == "rtt -" && AppsFormat::rtt(0.42) == "0.4ms" && AppsFormat::rtt(12.4) == "12ms");
  CHECK(AppsFormat::age(0.3) == "just now" && AppsFormat::age(12.2) == "12 s ago");
}

TEST(apps_model_cards_stale_forget_and_detail) {
  srf_engine::Context context;
  QueueDispatcher dispatcher;
  Robots apps(context, dispatcher);
  Store store(context, dispatcher, apps);
  Bus bus(context, dispatcher, apps);
  AppsModel model(store, bus);

  // 진짜 토픽으로 두 App 의 보고 (이름은 같아도 id 가 다르면 다른 카드)
  srf_engine::Node other(context, "robot", {{"node_diagnostics_period", 0.0}});
  other.publish(AppsModel::kTopic, msgs::String{report("pak", kPak, "pa23", kPa23, "out", 12.0, 0)});
  other.publish(AppsModel::kTopic, msgs::String{report("pa23", kPa23, "pak", kPak, "in", 12.0, 0)});
  CHECK(pump_until(dispatcher, [&] { return model.cards().size() == 2; }));
  const auto now = std::chrono::steady_clock::now();
  auto cards = model.cards(now);
  CHECK(cards[0].app == "pa23" && cards[1].app == "pak");  // label 순
  CHECK(apps.names() == (std::vector<std::string>{"pa23", "pak"}) && apps.last_seen_sec("pak"));  // srf/apps 로 알린 App 도 목록에 (구분 없음)
  CHECK(!cards[0].stale && cards[0].fade == 1.0 && cards[0].links[0].rtt_history.size() == 1);
  cards = model.cards(now + 30s);
  CHECK(cards.size() == 2 && cards[0].stale && cards[0].fade < 1.0 && cards[0].fade > 0.25);
  CHECK(model.cards(now + 61s).empty());  // 잊었다

  // 상세: 보이는 App 모두에 srf/apps/<id> — 작업 스레드에서, 결과는 화면 스레드로
  other.publish(AppsModel::kTopic, msgs::String{report("pak", kPak, "pa23", kPa23, "out", 12.0, 0)});
  other.publish(AppsModel::kTopic, msgs::String{report("pa23", kPa23, "pak", kPak, "in", 12.0, 0)});
  CHECK(pump_until(dispatcher, [&] { return model.cards().size() == 2; }));
  auto s1 = other.create_service<msgs::Empty, msgs::String>(std::string(AppsModel::kDetailService) + kPak, [](const msgs::Empty&) {
    return msgs::String{R"({"app":"pak","publishes":["cmd_vel","odom"],"subscribes":["scan"],"services":[]})"};
  });
  auto s2 = other.create_service<msgs::Empty, msgs::String>(std::string(AppsModel::kDetailService) + kPa23, [](const msgs::Empty&) {
    return msgs::String{R"({"app":"pa23","publishes":["cmd_vel"],"subscribes":[],"services":[]})"};
  });
  Lifetime owner;
  std::optional<Result<AppDetail>> got;
  model.detail(kPak).then(owner.guard(), [&](const Result<AppDetail>& r) { got = r; });
  CHECK(pump_until(dispatcher, [&] { return got.has_value(); }));
  CHECK(got && got->ok() && got->value().publishes.size() == 2);
  CHECK(got->value().shared_topics.count("cmd_vel") == 1 && got->value().shared_topics.count("odom") == 0);
}

TEST(apps_model_does_not_count_itself_as_app) {
  srf_engine::Context context;
  QueueDispatcher dispatcher;
  Robots apps(context, dispatcher);
  Store store(context, dispatcher, apps);
  Bus bus(context, dispatcher, apps);
  AppsModel model(store, bus);
  srf_engine::Node other(context, "robot", {{"node_diagnostics_period", 0.0}});
  other.publish(AppsModel::kTopic, msgs::String{report(context.name().c_str(), kPak, "pa23", kPa23, "out", 12.0, 0)});
  CHECK(pump_until(dispatcher, [&] { return model.cards().size() == 1; }));
  CHECK(apps.names().empty());
}

TEST(apps_model_merges_restarted_app_and_marks_apps) {
  srf_engine::Context context;
  QueueDispatcher dispatcher;
  Robots apps(context, dispatcher);
  Store store(context, dispatcher, apps);
  Bus bus(context, dispatcher, apps);
  AppsModel model(store, bus);
  srf_engine::Node other(context, "robot", {{"node_diagnostics_period", 0.0}});
  apps.seen("pak");
  other.publish(AppsModel::kTopic, msgs::String{report("pak", kPak, "pa23", kPa23, "out", 12.0, 0)});
  other.publish(AppsModel::kTopic, msgs::String{report("probe", kPa23, "pak", kPak, "out", 1.0, 0)});
  CHECK(pump_until(dispatcher, [&] { return model.cards().size() == 2; }));
  const auto old_heard = std::chrono::steady_clock::now();  // 옛 pak · probe 는 이때까지 들었다
  auto cards = model.cards();
  CHECK(cards[0].app == "pak" && cards[1].app == "probe");
  CHECK(apps.label("pak") == "pak#aaaaaa");  // srf/apps 의 id 로 모든 목록이 "이름#id"

  // pak 을 다시 켰다: 새 id 로 들린다
  std::this_thread::sleep_for(50ms);
  const auto new_heard = std::chrono::steady_clock::now();
  other.publish(AppsModel::kTopic, msgs::String{report("pak", "cccccccccccccccc", "pa23", kPa23, "out", 12.0, 0)});
  CHECK(pump_until(dispatcher, [&] { return model.cards().size() == 3; }));  // 옛 것도 아직 5 초 안
  CHECK(apps.label("pak") == "pak#cccccc");
  // 새 pak 은 아직 들리고 (5 초 안) 옛 것은 멈췄을 때: 옛 pak 은 새 pak 에 합쳐지고, 같은 이름이 없는 probe 는 흐린 채 남는다
  const auto at = new_heard + 4990ms;
  CHECK(at - old_heard > 5s);
  cards = model.cards(at);
  CHECK(cards.size() == 2 && cards[0].app == "pak" && cards[0].id == "cccccccccccccccc" && !cards[0].stale);
  CHECK(cards[1].app == "probe" && cards[1].stale);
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

TEST(apps_model_shows_clock_offset_of_each_app) {
  srf_engine::Context::Options options;
  options.network.name = "viz";
  options.network.security = false;
  options.network.host = "127.0.0.1";
  options.network.announce = false;
  srf_engine::Context context(options);
  QueueDispatcher dispatcher;
  Robots apps(context, dispatcher);
  Store store(context, dispatcher, apps);
  Bus bus(context, dispatcher, apps);
  AppsModel model(store, bus);
  options.network.name = "pak";
  options.network.host.clear();
  options.network.servers = {"127.0.0.1:" + std::to_string(context.peer_network()->port())};
  options.time_source = std::make_shared<ShiftedTime>();
  srf_engine::Context other(options);
  std::map<std::string, AppClock> clocks;
  CHECK(pump_until(dispatcher, [&] {
    clocks.clear();
    for (const auto& card : model.cards()) clocks[card.app] = card.clock;
    return clocks.count("pak") != 0 && clocks.count("viz") != 0 && clocks["pak"].off;
  }, 8000ms));
  const double shown = srf_viz::testing::shown_clock(clocks["pak"].text);
  CHECK(shown > 1.0 && shown < 1.4);
  if (shown <= 1.0 || shown >= 1.4) std::printf("  보인 글: %s\n", clocks["pak"].text.c_str());
  CHECK(clocks["viz"].text == "clock reference (this viz)" && !clocks["viz"].off);
  CHECK(AppClock::find(context, {}, "aaaaaaaaaaaaaaaa").text == "clock unknown");
}
