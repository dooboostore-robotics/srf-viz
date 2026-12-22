// 웹 Viz 플러그인 검사: 레지스트리 순서·덮어쓰기, plugins.json, configure()가 서비스 전에 불리고 add_www 폴더가 서빙되는지.
#undef NDEBUG  // assert는 Release 빌드에서도 검사한다 (connect/send도 assert 안에 있다)
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cassert>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>

#include <atomic>
#include <chrono>
#include <thread>

#include "srf_engine/context.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/net/topic_codec.hpp"
#include "srf_viz/web/context_link.hpp"
#include "srf_viz/web/web_rpc.hpp"
#include "srf_engine/util/json.hpp"
#include <condition_variable>
#include <mutex>
#include "srf_viz/web/viz_web.hpp"
#include "srf_viz/web/viz_web_plugins.hpp"

using namespace srf_viz::web;

namespace {

std::string http_get(std::uint16_t port, const std::string& path) {
  const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_port = htons(port);
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  assert(::connect(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0);
  const std::string request = "GET " + path + " HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n";
  assert(::send(fd, request.data(), request.size(), 0) == static_cast<ssize_t>(request.size()));
  std::string response;
  char buffer[4096];
  for (ssize_t n; (n = ::recv(fd, buffer, sizeof(buffer), 0)) > 0;) response.append(buffer, static_cast<std::size_t>(n));
  ::close(fd);
  return response;
}

struct Probe {
  bool configured = false;
  std::string folder;
};

class ProbePlugin final : public VizWebPlugin {
 public:
  explicit ProbePlugin(std::shared_ptr<Probe> probe) : VizWebPlugin({"probe", "Probe", "/plugins/probe.js"}), probe_(std::move(probe)) {}
  void configure(VizWebHost& host) override {
    probe_->configured = true;
    host.add_www(probe_->folder);
    host.add_topic({"probe/status", srf_engine::net::Kind::String, srf_engine::QOS_DEFAULT});
  }

 private:
  std::shared_ptr<Probe> probe_;
};


// 브라우저가 "토픽\0a,b" 로 보내면 연결된 App a · b 에게만 간다 (이름뿐이면 모두에게)
void context_link_send_reaches_only_the_chosen_robot() {
  using srf_engine::msgs::Twist;
  const auto options = [](const std::string& name, const std::vector<std::uint16_t>& servers = {}) {
    srf_engine::Context::Options o;
    o.network.name = name;
    o.network.host = "127.0.0.1";
    o.network.port = 0;
    for (const auto port : servers) o.network.add_server("127.0.0.1", port);
    return o;
  };
  srf_engine::Context r1(options("tg_r1")), r2(options("tg_r2"));
  srf_engine::Context viz(options("tg_viz", {r1.peer_network()->port(), r2.peer_network()->port()}));
  std::atomic<int> got1{0}, got2{0};
  auto s1 = r1.topics().subscribe<Twist>("cmd_vel_teleop", [&](const Twist&) { ++got1; }, srf_engine::QOS_COMMAND);
  auto s2 = r2.topics().subscribe<Twist>("cmd_vel_teleop", [&](const Twist&) { ++got2; }, srf_engine::QOS_COMMAND);
  ContextLink link(viz);
  srf_engine::net::RpcWriter writer;
  Twist twist;
  twist.linear.x = 0.1;
  srf_engine::net::find_topic_type(srf_engine::net::Kind::Twist)->encode(writer, &twist);
  const auto frame = [&](const std::string& topic) {
    return srf_engine::net::Frame{srf_engine::net::kFramePublish, topic, srf_engine::net::Kind::Twist, writer.data};
  };
  for (int i = 0; i < 100 && (got1 == 0 || got2 == 0); ++i) {  // 구독이 알려질 때까지 (대상 없이 = 모두에게)
    assert(link.send(frame("cmd_vel_teleop")));
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
  }
  assert(got1 > 0 && got2 > 0);
  std::this_thread::sleep_for(std::chrono::milliseconds(300));
  got1 = 0;
  got2 = 0;
  const auto pause = [] { std::this_thread::sleep_for(std::chrono::milliseconds(60)); };  // 명령 QoS 는 연속으로 오면 최신 것으로 합친다
  for (int i = 0; i < 3; ++i) {
    assert(link.send(frame(std::string("cmd_vel_teleop") + '\0' + "tg_r1")));
    pause();
  }
  assert(link.send(frame(std::string("cmd_vel_teleop") + '\0' + "tg_r1,tg_r2")));
  for (int i = 0; i < 100 && (got1 < 4 || got2 < 1); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(50));
  std::this_thread::sleep_for(std::chrono::milliseconds(300));
  assert(got1 == 4 && got2 == 1);
}


// 같은 이름의 로봇 둘: 꼬리표 "이름(16자리 id)" 로 보내면 그 하나에게만 간다
void context_link_send_by_id_tag_splits_same_named_robots() {
  using srf_engine::msgs::Twist;
  const auto by_name = app_filter_from_tag("pak");
  assert(by_name.id == 0 && by_name.name == "pak");
  const auto by_id = app_filter_from_tag("pak(00000000000000ff)");
  assert(by_id.id == 0xff && by_id.name.empty());
  assert(app_filter_from_tag("pak(f7d6c3)").name == "pak(f7d6c3)");  // 짧은 id 는 이름으로 본다
  const auto options = [](const std::vector<std::uint16_t>& servers = {}) {
    srf_engine::Context::Options o;
    o.network.name = "tg_same";
    o.network.host = "127.0.0.1";
    o.network.port = 0;
    for (const auto port : servers) o.network.add_server("127.0.0.1", port);
    return o;
  };
  srf_engine::Context r1(options()), r2(options());
  srf_engine::Context viz(options({r1.peer_network()->port(), r2.peer_network()->port()}));
  std::atomic<int> got1{0}, got2{0};
  auto s1 = r1.topics().subscribe<Twist>("cmd_vel_teleop", [&](const Twist&) { ++got1; }, srf_engine::QOS_COMMAND);
  auto s2 = r2.topics().subscribe<Twist>("cmd_vel_teleop", [&](const Twist&) { ++got2; }, srf_engine::QOS_COMMAND);
  ContextLink link(viz);
  srf_engine::net::RpcWriter writer;
  Twist twist;
  srf_engine::net::find_topic_type(srf_engine::net::Kind::Twist)->encode(writer, &twist);
  const auto frame = [&](const std::string& topic) {
    return srf_engine::net::Frame{srf_engine::net::kFramePublish, topic, srf_engine::net::Kind::Twist, writer.data};
  };
  for (int i = 0; i < 100 && (got1 == 0 || got2 == 0); ++i) {
    assert(link.send(frame("cmd_vel_teleop")));
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
  }
  std::this_thread::sleep_for(std::chrono::milliseconds(300));
  got1 = 0;
  got2 = 0;
  char id[17];
  std::snprintf(id, sizeof(id), "%016llx", static_cast<unsigned long long>(r2.id()));
  for (int i = 0; i < 3; ++i) {
    assert(link.send(frame(std::string("cmd_vel_teleop") + '\0' + "tg_same(" + id + ")")));
    std::this_thread::sleep_for(std::chrono::milliseconds(60));
  }
  for (int i = 0; i < 100 && got2 < 3; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(50));
  std::this_thread::sleep_for(std::chrono::milliseconds(300));
  assert(got1 == 0 && got2 == 3);
}

// 브라우저 rpc 에 "app" 을 주면 처리기가 부르는 서비스가 그 App 의 것으로 간다 (같은 이름을 로봇 둘이 제공해도) — 보는 로봇
void web_rpc_app_routes_service_calls_to_that_robot() {
  using srf_engine::msgs::String;
  const auto options = [](const std::string& name, const std::vector<std::uint16_t>& servers = {}) {
    srf_engine::Context::Options o;
    o.network.name = name;
    o.network.host = "127.0.0.1";
    o.network.port = 0;
    for (const auto port : servers) o.network.add_server("127.0.0.1", port);
    return o;
  };
  srf_engine::Context viz(options("rpcapp_viz"));
  const auto port = viz.peer_network()->port();
  srf_engine::Context a(options("rpcapp_a", {port})), b(options("rpcapp_b", {port}));
  auto sa = a.services().create_service<String, String>("rpcapp/who", [](const String&) { return String{"a"}; });
  auto sb = b.services().create_service<String, String>("rpcapp/who", [](const String&) { return String{"b"}; });
  WebRpc rpc(viz);
  rpc.add("who", [&viz](const srf_engine::Json&, const WebRpc::Notify&) {
    srf_engine::Json result = srf_engine::Json::object();
    result["who"] = viz.services().call<String, String>("rpcapp/who", String{}).data;
    return result;
  });
  rpc.start();
  const auto ask = [&rpc](const std::string& app) {
    std::mutex mutex;
    std::condition_variable cv;
    std::string reply;
    rpc.handle(R"({"id":1,"method":"who","app":")" + app + R"("})", [&](const std::string& text) {
      std::lock_guard<std::mutex> lock(mutex);
      reply = text;
      cv.notify_one();
    });
    std::unique_lock<std::mutex> lock(mutex);
    cv.wait_for(lock, std::chrono::seconds(8), [&] { return !reply.empty(); });
    return reply;
  };
  for (int i = 0; i < 100 && ask("rpcapp_b").find(R"("who":"b")") == std::string::npos; ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds(50));  // 서비스 광고가 올 때까지
  }
  for (int i = 0; i < 3; ++i) {
    assert(ask("rpcapp_a").find(R"("who":"a")") != std::string::npos);
    assert(ask("rpcapp_b").find(R"("who":"b")") != std::string::npos);
  }
  rpc.shutdown();
}

}  // namespace

int main() {
  // 레지스트리: 추가 순서, 같은 id는 자리 그대로 바꾼다, JS 전용 add(name, title, module).
  VizWebPluginRegistry registry;
  register_web_plugins(registry, {"diagnostics", "teleop"});
  registry.add("teleop", "Drive", "/plugins/drive.js");
  auto probe = std::make_shared<Probe>();
  registry.add("probe", [probe] { return std::make_unique<ProbePlugin>(probe); });
  assert((registry.ids() == std::vector<std::string>{"diagnostics", "teleop", "probe"}));
  assert(registry.create("teleop")->info().module == "/plugins/drive.js");
  assert(registry.create("nope") == nullptr);
  VizWebPluginRegistry drone;
  register_web_plugins(drone, {"teleop_drone"});
  assert(drone.create("teleop_drone")->info().module == "/plugins/teleop_drone.js");

  std::vector<std::unique_ptr<IVizWebPlugin>> plugins;
  plugins.push_back(registry.create("diagnostics"));
  assert(manifest_json(plugins) == R"([{"name":"diagnostics","title":"Diagnostics","module":"/plugins/diagnostics.js"}])");

  // configure()가 initialize()에서 불리고, 플러그인 www 폴더가 코어 www보다 먼저 서빙된다.
  const auto folder = std::filesystem::temp_directory_path() / "srf_viz_web_test_www";
  std::filesystem::create_directories(folder / "plugins");
  std::ofstream(folder / "plugins" / "probe.js") << "export function init() {} // probe";
  probe->folder = folder.string();

  srf_engine::Context context;
  VizWebOptions options;
  options.bind_address = "127.0.0.1";
  options.port = 0;
  options.robot_host.clear();
  VizWeb web(options, registry, context);
  std::string error;
  assert(web.initialize(error));
  assert(probe->configured);
  const std::string script = http_get(web.port(), "/plugins/probe.js");
  assert(script.find("200 OK") != std::string::npos && script.find("// probe") != std::string::npos);
  const std::string manifest = http_get(web.port(), "/plugins.json");
  assert(manifest.find(R"("name":"probe")") != std::string::npos && manifest.find("/plugins/drive.js") != std::string::npos);
  assert(http_get(web.port(), "/plugins/none.js").find("404") != std::string::npos);
  assert(http_get(web.port(), "/builtin_views.json").find(R"(["map","3d"])") != std::string::npos);  // 기본: 코어가 2D · 3D 를 만든다
  // www 폴더 밖의 파일은 어떤 꼴의 주소로도 주지 않는다 ("x/tmp/…" 는 첫 글자를 떼면, "//tmp/…" 는 root 에 이으면 절대 경로가 된다)
  const std::string outside = (std::filesystem::temp_directory_path() / "srf_viz_web_test_outside.txt").string();
  std::ofstream(outside) << "OUTSIDE";
  for (const std::string& target : {"x" + outside, "/" + outside, std::string("/../srf_viz_web_test_outside.txt"), "x" + outside + "?a=/b"}) {
    const std::string answer = http_get(web.port(), target);
    assert(answer.find("OUTSIDE") == std::string::npos && answer.find("400 Bad Request") != std::string::npos);
  }
  std::filesystem::remove(outside);
  {
    srf_engine::Context no_views_context;
    VizWebOptions no_views = options;
    no_views.builtin_views.clear();  // 멀티 로봇 등: 코어 뷰 없음
    VizWeb bare(no_views, registry, no_views_context);
    assert(bare.initialize(error));
    assert(http_get(bare.port(), "/builtin_views.json").find("[]") != std::string::npos);
  }
  std::filesystem::remove_all(folder);

  context_link_send_reaches_only_the_chosen_robot();
  context_link_send_by_id_tag_splits_same_named_robots();
  web_rpc_app_routes_service_calls_to_that_robot();
  std::printf("all tests passed (viz_web)\n");
  return 0;
}
