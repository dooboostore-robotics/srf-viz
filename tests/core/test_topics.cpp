// 토픽 모델 단위 시험: PrettyJson · TopicCatalog · TopicProbe (형식 없는 구독 · 로봇별) · TopicsModel (하나만 구독).
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <string>
#include <thread>

#include "srf_engine/context.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/net/net_peer.hpp"
#include "srf_engine/net/topic_codec.hpp"
#include "srf_engine/node.hpp"
#include "srf_viz/core/models/topics/app_topics.hpp"
#include "srf_viz/core/models/topics/pretty_json.hpp"
#include "srf_viz/core/models/topics/topic_choice.hpp"
#include "srf_viz/core/models/topics/topic_detail.hpp"
#include "srf_viz/core/models/topics/topics_model.hpp"
#include "srf_viz/core/queue_dispatcher.hpp"
#include "srf_viz/core/store.hpp"
#include "support/check.hpp"

struct SlowText { std::string data; };  // its encoding takes a while: a callback that still runs
SRF_MESSAGE_NAME(SlowText, "test/SlowText")

using namespace srf_viz::core;
using namespace std::chrono_literals;

namespace {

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

// 이 스레드의 발행을 다른 App (로봇) 이 보낸 것처럼 (peer 에서 받은 것과 같은 길)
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

}  // namespace

TEST(pretty_json_indents_and_keeps_flat_arrays_inline) {
  const auto lines = PrettyJson::lines(R"({"a":1,"s":"x{,}\"y","v":[1,2,3],"o":{"b":[{"c":true}],"e":{},"f":[]}})");
  const std::vector<std::string> want = {
      "{",
      R"(  "a": 1,)",
      R"(  "s": "x{,}\"y",)",
      R"(  "v": [1, 2, 3],)",
      R"(  "o": {)",
      R"(    "b": [)",
      "      {",
      R"(        "c": true)",
      "      }",
      "    ],",
      R"(    "e": {},)",
      R"(    "f": [])",
      "  }",
      "}",
  };
  CHECK(lines == want);
  CHECK(PrettyJson::lines(R"({"a":1,"b":2,"c":3})", 2).size() == 2);
  CHECK(PrettyJson::lines("[\"a]\",\"b\"]") == std::vector<std::string>{"[\"a]\", \"b\"]"});
}

TEST(topic_catalog_lists_published_topics_and_refreshes_on_period) {
  srf_engine::Context context;
  srf_engine::Node other(context, "robot", {{"node_diagnostics_period", 0.0}});
  auto unused = other.subscribe<srf_engine::msgs::Twist>("only_subscribed", [](const srf_engine::msgs::Twist&) {});
  other.publish("cmd_vel", twist(1));
  QueueDispatcher dispatcher;
  Robots apps(context, dispatcher);
  TopicCatalog catalog(context, apps);
  int changed = 0;
  Connection c = catalog.changed.connect([&] { ++changed; });
  const auto t0 = TopicCatalog::Clock::now();
  catalog.tick(t0);
  CHECK(changed == 1);
  CHECK(catalog.find("cmd_vel") != nullptr && catalog.find("cmd_vel")->type == "geometry_msgs/Twist");
  CHECK(catalog.find("only_subscribed") == nullptr);  // 발행된 적 없는 통로는 토픽이 아니다
  other.publish("odom_x", twist(2));
  catalog.tick(t0 + 1s);
  CHECK(catalog.find("odom_x") == nullptr);  // 아직 kPeriod 전
  catalog.tick(t0 + 2s);
  CHECK(catalog.find("odom_x") != nullptr && changed == 2);
  catalog.tick(t0 + 4s);
  CHECK(changed == 2);  // 그대로면 알리지 않는다
  CHECK(catalog.entries().front().name == "cmd_vel");
}

namespace {
// 이 컴퓨터 안에서 viz 에 붙은 App
srf_engine::Context::Options network_named(const std::string& name, const srf_engine::Context* server = nullptr) {
  srf_engine::Context::Options options;
  options.network.name = name;
  options.network.security = false;
  options.network.announce = false;
  if (server == nullptr) options.network.host = "127.0.0.1";
  else options.network.servers = {"127.0.0.1:" + std::to_string(server->peer_network()->port())};
  return options;
}
}  // namespace

TEST(topic_catalog_lists_the_topics_of_the_chosen_apps) {
  srf_engine::Context viz(network_named("viz"));
  srf_engine::Context pak(network_named("pak", &viz)), pa23(network_named("pa23", &viz));
  srf_engine::Node base(pak, "base"), other(pa23, "base");
  const auto odom = base.create_publisher<srf_engine::msgs::Twist>("odom_x");
  const auto odom2 = other.create_publisher<srf_engine::msgs::Twist>("odom_x");
  const auto scan = other.create_publisher<srf_engine::msgs::Twist>("scan_x");
  QueueDispatcher dispatcher;
  Robots apps(viz, dispatcher);
  Store store(viz, dispatcher, apps);
  TopicsModel model(store);
  const auto has = [&](const std::string& app, const std::string& topic) {
    const auto& entries = model.catalog().entries();
    return std::any_of(entries.begin(), entries.end(), [&](const auto& entry) { return entry.app == app && entry.name == topic; });
  };
  const auto shows = [&](auto pred) { return pump_until(dispatcher, [&] { apps.refresh(); model.tick(); return pred(); }, 5000ms); };
  apps.seen("pak"), apps.seen("pa23");
  apps.set_focus("pak");
  apps.select_none();
  CHECK(shows([&] { return has("pak", "odom_x"); }));
  CHECK(!has("pa23", "odom_x") && !has("pa23", "scan_x") && !has("pak", "scan_x"));
  apps.set_targeted("pa23", true);
  CHECK(shows([&] { return has("pa23", "scan_x"); }));
  CHECK(has("pak", "odom_x") && has("pa23", "odom_x"));
  // 같은 토픽이라도 빈도는 App 마다
  CHECK(model.toggle_subscribed("odom_x"));
  CHECK(pump_until(dispatcher, [&] { odom.publish(twist(1)); return model.hz("odom_x", "pak").value_or(0) > 0; }, 5000ms));
  CHECK(model.hz("odom_x", "pa23") == 0.0);
  apps.set_targeted("pak", false);
  CHECK(shows([&] { return !has("pak", "odom_x"); }));
  CHECK(has("pa23", "scan_x"));
}

// 고르지 않은 App 은 보내지도 않는다: 그 App 이 아는 구독 수가 0 이 된다
TEST(app_topics_closes_while_an_app_does_not_answer) {
  srf_engine::Context::Options door, mine;
  door.network.name = "robot", door.network.host = "127.0.0.1", door.network.announce = false, door.network.security = false;
  srf_engine::Context robot(door);
  mine.network.name = "viz", mine.network.announce = false, mine.network.security = false;
  mine.network.add_server("127.0.0.1", robot.peer_network()->port());
  srf_engine::Context viz(mine);
  srf_engine::Node arm(robot, "arm"), asking(viz, "asking");
  std::atomic<bool> silent{true}, busy{false};
  arm.create_service<srf_engine::msgs::String, srf_engine::msgs::String>("slow", [&](const srf_engine::msgs::String& in) {  // the services of an App answer one after the other
    for (busy = true; silent;) std::this_thread::sleep_for(5ms);
    return in;
  });
  const auto until = [](const std::function<bool()>& done) {
    for (int i = 0; i < 400 && !done(); ++i) std::this_thread::sleep_for(10ms);
    return done();
  };
  const auto offered = [&](const std::string& start) {
    const auto services = viz.peer_network()->remote_services();
    return std::any_of(services.begin(), services.end(), [&](const auto& name) { return name.starts_with(start); });
  };
  CHECK(until([&] { return offered("slow") && offered("srf/apps/"); }));
  std::thread caller([&] { try { (void)asking.call_service<srf_engine::msgs::String, srf_engine::msgs::String>("slow", {}); } catch (const std::exception&) {} });
  CHECK(until([&] { return busy.load(); }));
  std::chrono::steady_clock::time_point begin;
  {
    AppTopics topics(viz);
    topics.tick({"robot"});
    std::this_thread::sleep_for(200ms);
    CHECK(topics.version() == 0);  // it still waits for the answer
    begin = std::chrono::steady_clock::now();
  }
  CHECK(std::chrono::steady_clock::now() - begin < 1s);
  silent = false;
  caller.join();
}

TEST(reception_asks_only_the_picked_apps) {
  srf_engine::Context viz(network_named("viz"));
  srf_engine::Context pak(network_named("pak", &viz)), pa23(network_named("pa23", &viz));
  QueueDispatcher dispatcher;
  Robots apps(viz, dispatcher);
  Store store(viz, dispatcher, apps);
  store.topic<srf_engine::msgs::Twist>("odom_x");
  const auto wanted = [&](std::size_t from_pak, std::size_t from_pa23) {
    return pump_until(dispatcher, [&] { return pak.topics().subscription_count("odom_x") == from_pak && pa23.topics().subscription_count("odom_x") == from_pa23; }, 5000ms);
  };
  apps.seen("pak"), apps.seen("pa23");
  apps.set_focus("pak");
  apps.select_none();
  CHECK(wanted(1, 0));
  apps.set_targeted("pa23", true);
  CHECK(wanted(1, 1));
  auto& reception = store.reception();
  reception.mute("odom_x", "pak", true);
  CHECK(wanted(0, 1) && reception.muted("odom_x", "pak") && !reception.muted("odom_x"));
  reception.mute("odom_x", true);
  CHECK(wanted(0, 0) && reception.muted("odom_x"));
  reception.mute("odom_x", false), reception.mute("odom_x", "pak", false);
  apps.set_targeted("pa23", false);
  CHECK(wanted(1, 0));
  reception.from_all("odom_x");
  CHECK(wanted(1, 1));
}

TEST(topic_probe_counts_per_app_and_follows_focus) {
  srf_engine::Context context;
  QueueDispatcher dispatcher;
  Robots apps(context, dispatcher);
  srf_engine::Node other(context, "robot", {{"node_diagnostics_period", 0.0}});
  auto probe = TopicProbe::open(context, dispatcher, apps, "cmd_vel", "geometry_msgs/Twist");
  CHECK(probe->decodable() && probe->has_json() && probe->error().empty());
  int changed = 0;
  Connection c = probe->changed.connect([&] { ++changed; });
  other.publish("cmd_vel", twist(1));
  {
    AsApp pak(9001, "pak");
    other.publish("cmd_vel", twist(2));
    other.publish("cmd_vel", twist(3));
  }
  CHECK(pump_until(dispatcher, [&] { return probe->count() == 3; }));
  CHECK(changed >= 1 && changed <= 3);  // 몰아서
  CHECK(probe->robots() == (std::vector<std::string>{"", "pak"}));
  CHECK(apps.names() == (std::vector<std::string>{"pak"}) && apps.focus() == "pak");  // 무엇이든 낸 App 은 App (구분 없음) — 첫 App 이 ★
  const auto pak = probe->sample_from("pak");
  CHECK(pak && pak->count == 2 && pak->bytes > 0);
  CHECK(pak && pak->json.find("\"linear\"") != std::string::npos);
  CHECK(probe->shown_app() == std::optional<std::string>("pak"));  // 가장 최근
  apps.set_focus("");
  other.publish("cmd_vel", twist(4));
  CHECK(pump_until(dispatcher, [&] { return probe->count() == 4; }));
  CHECK(probe->shown_app() == std::optional<std::string>(""));
  apps.set_focus("pak");
  CHECK(probe->shown_app() == std::optional<std::string>("pak"));
  apps.set_focus("pa23");
  CHECK(!probe->shown_app());  // 보는 로봇이 안 보냈다
  probe->stop();
  other.publish("cmd_vel", twist(5));
  std::this_thread::sleep_for(30ms);
  dispatcher.drain();
  CHECK(probe->count() == 4);
}

TEST(topic_probe_waits_for_a_callback_that_runs_before_it_goes) {  // the callback tells Robots and the dispatcher, and they go next
  static std::atomic<bool> in{false}, encoded{false};
  srf_engine::net::register_topic_type<SlowText>(
      250, [](srf_engine::net::RpcWriter& out, const SlowText& m) { in = true, std::this_thread::sleep_for(100ms), out.str(m.data), encoded = true; },
      [](srf_engine::net::RpcReader& r, SlowText& m) { return m.data = r.str(), true; });
  srf_engine::Context::Options threads;
  threads.executor_threads = 2;  // without them the publisher runs the callback itself
  srf_engine::Context context(threads);
  {
    QueueDispatcher dispatcher;
    Robots apps(context, dispatcher);
    auto probe = TopicProbe::open(context, dispatcher, apps, "slow", "test/SlowText");
    context.topics().publish("slow", SlowText{"x"});
    CHECK(pump_until(dispatcher, [&] { return in.load(); }));
    probe.reset();
    CHECK(encoded);
  }
}

TEST(topic_probe_without_codec_does_not_subscribe) {
  srf_engine::Context context;
  QueueDispatcher dispatcher;
  Robots apps(context, dispatcher);
  auto probe = TopicProbe::open(context, dispatcher, apps, "weird", "nobody/Knows");
  CHECK(!probe->decodable() && !probe->has_json());
  CHECK(probe->robots().empty());
}

TEST(topic_probe_shows_the_newest_of_two_nodes) {  // 한꺼번에 와도 (latched) 앞 노드의 것이 남지 않는다
  srf_engine::Context context;
  QueueDispatcher dispatcher;
  Robots apps(context, dispatcher);
  srf_engine::Node first(context, "map_server"), second(context, "cartographer_node");
  auto probe = TopicProbe::open(context, dispatcher, apps, "cmd_vel", "geometry_msgs/Twist");
  first.publish("cmd_vel", twist(1.5));
  second.publish("cmd_vel", twist(7.5));
  CHECK(pump_until(dispatcher, [&] { return probe->count() == 2; }));
  const auto shown = probe->sample_from("");
  CHECK(shown && shown->json.find("7.5") != std::string::npos);
}

TEST(topics_model_subscribes_only_the_chosen_topic) {
  srf_engine::Context context;
  QueueDispatcher dispatcher;
  Robots apps(context, dispatcher);
  Store store(context, dispatcher, apps);
  srf_engine::Node other(context, "robot", {{"node_diagnostics_period", 0.0}});
  other.publish("a", twist(1));
  other.publish("b", twist(1));
  TopicsModel model(store);
  CHECK(model.catalog().entries().size() >= 2);
  const auto subscribers = [&](const std::string& name) {
    for (const auto& info : context.topics().topic_info()) {
      if (info.topic == name) return info.subscribers;
    }
    return std::size_t{0};
  };
  model.watch("nope");
  CHECK(model.probe() == nullptr);
  model.watch("a");
  CHECK(model.watching() == "a" && subscribers("a") == 1 && subscribers("b") == 0);
  model.watch("b");
  CHECK(model.watching() == "b" && subscribers("a") == 0 && subscribers("b") == 1);
  other.publish("b", twist(2));
  CHECK(pump_until(dispatcher, [&] { return model.probe()->count() == 1; }));
  model.unwatch();
  CHECK(model.probe() == nullptr && subscribers("b") == 0);
}

TEST(topics_model_toggle_subscribes_and_reports_hz) {
  srf_engine::Context context;
  QueueDispatcher dispatcher;
  Robots apps(context, dispatcher);
  Store store(context, dispatcher, apps);
  srf_engine::Node other(context, "robot", {{"node_diagnostics_period", 0.0}});
  other.publish("a", twist(1));
  other.publish("b", twist(1));
  TopicsModel model(store);
  CHECK(!model.hz("a") && !model.subscribed("a"));  // 구독 안 한 토픽은 빈도를 모른다
  CHECK(!model.toggle_subscribed("nope"));
  CHECK(model.toggle_subscribed("a") && model.subscribed("a"));
  for (int i = 0; i < 5; ++i) {
    other.publish("a", twist(1));
    std::this_thread::sleep_for(10ms);
  }
  CHECK(pump_until(dispatcher, [&] { return model.hz("a").value_or(0) > 0.0; }));
  store.topic<srf_engine::msgs::Twist>("b");  // Store 가 받는 토픽도 빈도가 있다 (0 이라도)
  CHECK(model.hz("b").has_value());
  CHECK(!model.toggle_subscribed("a") && !model.subscribed("a") && !model.hz("a"));
}

TEST(topic_detail_texts_say_none_and_unknown) {
  srf_engine::Context context;
  srf_engine::Node teleop(context, "teleop"), mux(context, "twist_mux");
  auto subscription = mux.subscribe<srf_engine::msgs::Twist>("cmd_vel_teleop", [](const srf_engine::msgs::Twist&) {}, srf_engine::QOS_COMMAND);
  auto handle = teleop.create_publisher<srf_engine::msgs::Twist>("cmd_vel_teleop", srf_engine::QOS_CMD_VEL);
  auto detail = TopicDetail::ask(context, "cmd_vel_teleop");
  CHECK(detail.type == "geometry_msgs/Twist");
  CHECK(detail.publishers.size() == 1 && detail.subscriptions.size() == 1 && detail.unknown.empty());
  CHECK(detail.publishers[0].app.rfind("srf#", 0) == 0 && detail.publishers[0].node == srf_engine::net::app_tag("teleop", teleop.id(), 6) && detail.publishers[0].node_class == "srf_engine::Node");
  CHECK(detail.publishers[0].qos == "depth 1 · volatile · lifespan 0.3 s · deadline none");
  CHECK(detail.publishers[0].stats.empty());
  CHECK(detail.subscriptions[0].qos == "depth 1 · volatile · lifespan none · deadline none");
  CHECK(detail.subscriptions[0].stats == "received 0 · dropped 0 (queue full 0 · late 0) · age ? · deadline missed 0 · incompatible 0");  // 아직 못 받았다: 나이는 모른다
  handle.publish(twist(0.1));
  context.topics().publish("cmd_vel_teleop", twist(0.1), srf_engine::QOS_KEEP_ALL);
  detail = TopicDetail::ask(context, "cmd_vel_teleop");
  CHECK(detail.publishers.size() == 2 && detail.publishers[0].node == "?" && detail.publishers[0].node_class == "?");  // 노드를 거치지 않았다
  CHECK(detail.publishers[0].qos.rfind("depth unlimited", 0) == 0);
  CHECK(detail.subscriptions[0].stats.rfind("received 2 · dropped 0", 0) == 0 && detail.subscriptions[0].stats.find("age ?") == std::string::npos);
  CHECK(TopicDetail::ask(context, "nothing").type == "?");
}

TEST(topic_choice_lists_publishers_of_one_type) {
  const auto info = srf_engine::Json::parse(R"({"endpoints": [
    {"topic": "phone/imu", "type": "sensor_msgs/Imu", "publisher": true}, {"topic": "imu/data", "type": "sensor_msgs/Imu", "publisher": true},
    {"topic": "phone/imu", "type": "sensor_msgs/Imu", "publisher": true}, {"topic": "other/imu", "type": "sensor_msgs/Imu", "publisher": false},
    {"topic": "scan", "type": "sensor_msgs/LaserScan", "publisher": true}]})");
  CHECK((topics_of_type(*info, "sensor_msgs/Imu") == std::vector<std::string>{"imu/data", "phone/imu"}));
  CHECK(topics_of_type(*srf_engine::Json::parse(R"({"error": "x"})"), "sensor_msgs/Imu").empty());

  srf_engine::Context context;  // 이 App 안의 것 (네트워크 없이)
  srf_engine::Node node(context, "phone");
  const auto imu = node.create_publisher<srf_engine::msgs::Imu>("phone/imu");
  const auto listener = node.subscribe<srf_engine::msgs::Imu>("other/imu", [](const srf_engine::msgs::Imu&) {});
  const auto mine = topics_of_type(context, "sensor_msgs/Imu");
  CHECK(mine.complete && mine.topics == std::vector<std::string>{"phone/imu"});
  CHECK(!topics_of_type(context, "sensor_msgs/Imu", "no_such_app").complete);  // 답한 App 이 없다: "없다" 가 아니라 모른다
}
