// 웹 Viz 플러그인 검사: 레지스트리 순서·덮어쓰기, plugins.json, configure()가 서비스 전에 불리고 add_www 폴더가 서빙되는지.
#undef NDEBUG  // assert는 Release 빌드에서도 검사한다 (connect/send도 assert 안에 있다)
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include <atomic>
#include <chrono>
#include <thread>

#include "srf_engine/context.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/node.hpp"
#include "srf_engine/net/net_protocol.hpp"
#include "srf_engine/net/topic_codec.hpp"
#include "srf_viz/web/context_link.hpp"
#include "srf_viz/web/web_rpc.hpp"
#include "srf_viz/web/websocket.hpp"
#include "srf_engine/util/json.hpp"
#include <condition_variable>
#include <mutex>
#include "srf_viz/web/http_server.hpp"
#include "srf_viz/web/viz_web.hpp"
#include "srf_viz/web/viz_web_plugins.hpp"
#include "support/web_client.hpp"
#include "web/test_page.hpp"
#include "web/test_actions.hpp"
#include "web/test_stops.hpp"
#include "web/test_tls.hpp"
#include "web/channel/topic_channel.hpp"
#include "web/tls/tls_context.hpp"

using namespace srf_viz::web;

namespace {

std::string g_https;  // 이 폴더의 인증서로 같은 시험을 한 번 더. 비면 평문

std::string authority() { return g_https.empty() ? "" : g_https + "/authority.crt"; }
std::string scheme() { return g_https.empty() ? "http://" : "https://"; }

void start(HttpServer& server) {
  if (!g_https.empty()) server.set_tls(std::make_shared<TlsContext>(g_https));
  server.start();
}

// headers: Host 줄부터 (기본은 이 PC 에서 연 브라우저). WebSocket 이 열리면 101 까지만 읽는다
std::string http(std::uint16_t port, const std::string& request_line, const std::string& headers) {
  WebClient client(port, authority());
  client.send(request_line + " HTTP/1.1\r\n" + headers + "Connection: close\r\n\r\n");
  return client.response();
}

std::string http_get(std::uint16_t port, const std::string& path) { return http(port, "GET " + path, "Host: localhost\r\n"); }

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


// 브라우저가 "토픽\0a\0b" 로 보내면 연결된 App a · b 에게만, 한 번씩 간다 (이름뿐이면 모두에게)
void context_link_send_reaches_only_the_chosen_app() {
  using srf_engine::msgs::Twist;
  const auto options = [](const std::string& name, const std::vector<std::uint16_t>& servers = {}) {
    srf_engine::Context::Options o;
    o.network.name = name;
    o.network.security = false;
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
  srf_engine::Node mux(r1, "mux");
  std::atomic<int> got_mux{0};
  auto s3 = mux.subscribe<Twist>("cmd_vel_teleop", [&](const Twist&) { ++got_mux; }, srf_engine::QOS_COMMAND);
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
  assert(link.send(frame(std::string("cmd_vel_teleop") + '\0' + "tg_r1" + '\0' + "/tg_r.*/")));  // r1 은 두 칸에 맞아도 한 번
  for (int i = 0; i < 100 && (got1 < 4 || got2 < 1); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(50));
  std::this_thread::sleep_for(std::chrono::milliseconds(300));
  assert(got1 == 4 && got2 == 1);
  got_mux = 0;
  assert(link.send(frame(std::string("cmd_vel_teleop") + '\0' + "tg_r1:mux")));  // 노드 하나에게만
  for (int i = 0; i < 100 && got_mux < 1; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(50));
  std::this_thread::sleep_for(std::chrono::milliseconds(300));
  assert(got_mux == 1 && got1 == 4 && got2 == 1);
  assert(s1.base()->last_had_lifespan());  // 브라우저의 속도 명령에도 유통기한 (QOS_CMD_VEL)
}


// 연결을 알리는 것이 던져도 뷰어는 살고, 그것을 다시 알린다
void context_link_status_outlives_an_error() {
  srf_engine::Context::Options options;
  options.network.name = "tg_viz";
  options.network.security = false;
  options.network.host = "127.0.0.1";
  options.network.port = 0;
  srf_engine::Context viz(options);
  ContextLink link(viz);
  std::atomic<int> away{0}, there{0};
  link.set_status_handler([&](bool connected) {
    if (++(connected ? there : away) == 1) throw std::runtime_error("no");
  });
  link.start();
  for (int i = 0; i < 100 && away < 2; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(20));
  options.network.name = "tg_robot";
  options.network.add_server("127.0.0.1", viz.peer_network()->port());
  srf_engine::Context robot(options);
  for (int i = 0; i < 100 && there < 2; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(50));
  std::this_thread::sleep_for(std::chrono::milliseconds(600));
  assert(away == 2 && there == 2);  // 알린 뒤에는 되풀이하지 않는다
}

// 같은 이름의 로봇 둘: 꼬리표 "이름#id" 로 보내면 그 하나에게만 간다
void context_link_send_by_id_tag_splits_same_named_apps() {
  using srf_engine::msgs::Twist;
  const auto options = [](const std::vector<std::uint16_t>& servers = {}) {
    srf_engine::Context::Options o;
    o.network.name = "tg_same";
    o.network.security = false;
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
  for (const char* wrong : {"tg_same#12", "", "/tg("}) assert(!link.send(frame(std::string("cmd_vel_teleop") + '\0' + wrong)));  // id 가 너무 짧다 · 비었다 (모두가 아니다) · 잘못된 regex
  for (int i = 0; i < 3; ++i) {
    assert(link.send(frame(std::string("cmd_vel_teleop") + '\0' + srf_engine::net::app_tag("tg_same", r2.id(), 16))));
    std::this_thread::sleep_for(std::chrono::milliseconds(60));
  }
  for (int i = 0; i < 100 && got2 < 3; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(50));
  std::this_thread::sleep_for(std::chrono::milliseconds(300));
  assert(got1 == 0 && got2 == 3);
}

// 브라우저 rpc 에 "app" 을 주면 처리기가 부르는 서비스가 그 App 의 것으로 간다 (같은 이름을 로봇 둘이 제공해도) — 보는 로봇
void web_rpc_app_routes_service_calls_to_that_app() {
  using srf_engine::msgs::String;
  const auto options = [](const std::string& name, const std::vector<std::uint16_t>& servers = {}) {
    srf_engine::Context::Options o;
    o.network.name = name;
    o.network.security = false;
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
  rpc.add_service("who", [&viz](const srf_engine::Json&) {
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
  assert(ask("rpcapp_a:arm").find(R"("ok":false)") != std::string::npos);  // 노드 하나로 좁히지 않는다
  rpc.shutdown();
}

// 다른 기기 (Host 가 이 PC 의 IP) 는 PIN 을 넣기 전에 PIN 화면 말고 아무것도 못 받는다. 프록시 · 남의 페이지 · 남의 도메인도 막는다
void only_the_pin_page_is_served_before_login() {
  HttpServer server("127.0.0.1", 0, {SRF_VIZ_WEB_ROOT}, {}, [] { return std::string("[\"plugins\"]"); });
  server.set_packages({{"demo", SRF_VIZ_WEB_ROOT}});
  start(server);
  const auto port = server.port();
  const std::string address = "10.0.0.5:" + std::to_string(port);
  const std::string phone = "Host: " + address + "\r\n";
  const std::string upgrade = "Upgrade: websocket\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n";
  const auto starts = [](const std::string& text, const std::string& head) { return text.rfind("HTTP/1.1 " + head, 0) == 0; };
  const std::vector<std::string> closed{"/app.js", "/build.json", "/style.css", "/plugins.json", "/lang.json", "/builtin_views.json", "/package/demo/app.js", topic_path(), "/none", "/pin.html"};

  for (const auto& path : closed) assert(starts(http(port, "GET " + path, phone), "401"));
  assert(starts(http(port, "GET " + topic_path(), phone + upgrade), "401"));
  const std::string page = http(port, "GET /?view=map", phone);
  assert(starts(page, "200") && page.find("one-time-code") != std::string::npos && page.find("app.js") == std::string::npos);
  assert(page.find(server.pin()) == std::string::npos);
  const std::string policy = "Content-Security-Policy: script-src 'self';";  // PIN 화면만 스크립트가 안에 있다
  assert(page.find(policy) == std::string::npos);

  assert(starts(http(port, "POST /login", phone), "403"));  // PIN 없이
  const std::string opened = http(port, "POST /login", phone + "X-Srf-Pin: " + server.pin() + "\r\n");
  assert(starts(opened, "200") && opened.find("HttpOnly; SameSite=Strict; Path=/") != std::string::npos);
  const auto from = opened.find("Set-Cookie: ") + 12;
  const std::string session = "Cookie: a=b; " + opened.substr(from, opened.find(';', from) - from) + "\r\n";
  assert(session.size() > std::string("Cookie: a=b; srf_viz_=\r\n").size() + 32);
  assert(starts(http(port, "GET /app.js", phone + session), "200"));
  assert(starts(http(port, "GET /package/demo/app.js", phone + session), "200"));
  assert(starts(http(port, "GET " + topic_path(), phone + session + upgrade + "Origin: " + scheme() + address + "\r\n"), "101"));
  assert(starts(http(port, "GET " + topic_path(), phone + session + upgrade + "Origin: http://evil.example\r\n"), "403"));
  assert(starts(http(port, "GET /app.js", phone + "Cookie: srf_viz_" + std::to_string(port) + "=\r\n"), "401"));
  HttpServer again("127.0.0.1", 0, {SRF_VIZ_WEB_ROOT}, {});  // 다시 켜면 세션은 무효
  start(again);
  std::string old = session;
  old.replace(old.find(std::to_string(port)), std::to_string(port).size(), std::to_string(again.port()));
  assert(starts(http(again.port(), "GET /app.js", phone + old), "401"));

  for (const std::string host : {"localhost:", "localhost:80a", "localhost:80:80", "localhost: 80", "[::1]evil.example", "[::1", "10.0.0.5:-1"}) assert(starts(http(port, "GET /", "Host: " + host + "\r\n"), "403"));
  assert(starts(http(port, "GET /", "Host: [::1]:" + std::to_string(port) + "\r\n"), "200"));

  // 이 PC: PIN 없이. 다른 사이트의 페이지 · 리바인딩한 도메인 · 프록시는 아니다
  const std::string local = "Host: localhost:" + std::to_string(port) + "\r\n";
  for (const std::string path : {"/", "/index.html", "/app.js", "/package/demo/index.html"}) {
    const std::string answer = http(port, "GET " + path, local);
    assert(starts(answer, "200") && answer.substr(0, answer.find("\r\n\r\n")).find(policy) != std::string::npos);
  }
  assert(starts(http(port, "GET " + topic_path(), local + upgrade + "Origin: " + scheme() + "localhost:" + std::to_string(port) + "\r\n"), "101"));
  for (const std::string origin : {std::string("http://evil.example"), scheme() + "localhost:3000", (g_https.empty() ? "https://localhost:" : "http://localhost:") + std::to_string(port), std::string("null")}) {
    assert(starts(http(port, "GET " + topic_path(), local + upgrade + "Origin: " + origin + "\r\n"), "403"));
  }
  for (const std::string host : {"", "Host: evil.example\r\n", "Host: localhost.evil.example\r\n", "Host: [\r\n", "Host: :80\r\n"}) {
    assert(starts(http(port, "GET /", host), "403"));
  }
  assert(starts(http(port, "GET /app.js", local + "X-Forwarded-For: 10.0.0.9\r\n"), "401"));
  assert(starts(http(port, "POST /app.js", local), "405"));
}

void wrong_pins_wait_longer_but_open_sessions_stay() {
  using std::chrono::seconds;
  PinLogin login;
  assert(login.pin().size() == 6 && login.pin().find_first_not_of("0123456789") == std::string::npos);
  const std::string wrong = login.pin() == "000000" ? "000001" : "000000";
  auto now = PinLogin::Clock::now();
  const auto session = login.login("10.0.0.1", login.pin(), now).session;
  assert(session.size() == 32 && login.has_session(session) && !login.has_session("") && !login.has_session(wrong));

  for (int i = 0; i < 4; ++i) assert(login.login("10.0.0.2", wrong, now).wait_s == 0);
  assert(login.login("10.0.0.2", wrong, now).wait_s == 1);
  const auto blocked = login.login("10.0.0.2", login.pin(), now);  // 기다리는 동안은 맞아도 열지 않는다
  assert(!blocked.checked && blocked.session.empty() && blocked.wait_s == 1);
  assert(login.login("10.0.0.2", wrong, now += seconds(1)).wait_s == 2);
  assert(!login.login("10.0.0.3", login.pin(), now).session.empty());  // 다른 주소는 아직 괜찮다

  for (int i = 0; i < 14; ++i) assert(login.login("10.0.1." + std::to_string(i), wrong, now).checked);  // 주소를 나눠도 전체 20 번
  assert(!login.login("10.0.0.4", login.pin(), now).checked);
  int checked = 0;
  for (int i = 0; i < 24 * 3600; ++i) checked += login.login("10.1." + std::to_string(i / 250) + "." + std::to_string(i % 250), wrong, now += seconds(1)).checked;
  assert(checked < 1500);  // 하루 내내 넣어도 백만 가지 중 이만큼
  assert(login.has_session(session));
  assert(!login.login("10.0.0.4", login.pin(), now + seconds(60)).session.empty());
  std::set<std::string> pins;
  for (int i = 0; i < 50; ++i) pins.insert(PinLogin().pin());
  assert(pins.size() > 45);
}

// 늦게 붙은 브라우저도 App 마다 tf_static 을 모두 받는다 (낸 노드마다 메시지가 따로다: URDF 고정 관절 · map → odom)
void late_browser_gets_every_tf_static_of_an_app() {
  HttpServer server("127.0.0.1", 0, {SRF_VIZ_WEB_ROOT}, {});
  start(server);
  const std::string topic = std::string("tf_static") + '\0' + "robot#0123456789abcdef";
  for (const std::string payload : {"URDF-JOINTS", "MAP-TO-ODOM"}) {
    std::vector<std::uint8_t> frame{srf_engine::net::kFrameTopic, static_cast<std::uint8_t>(topic.size()), 0};
    frame.insert(frame.end(), topic.begin(), topic.end());
    frame.push_back(3);  // TFMessage
    frame.insert(frame.end(), payload.begin(), payload.end());
    server.topics().broadcast_binary(frame);
  }
  WebClient client(server.port(), authority());
  client.wait(2000);
  client.send("GET " + topic_path() + " HTTP/1.1\r\nHost: localhost\r\nUpgrade: websocket\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n\r\n");
  std::string got;
  char buffer[4096];
  const auto both = [&] { return got.find("URDF-JOINTS") != std::string::npos && got.find("MAP-TO-ODOM") != std::string::npos; };
  for (ssize_t n; !both() && (n = client.receive(buffer, sizeof(buffer))) > 0;) got.append(buffer, static_cast<std::size_t>(n));
  assert(both());
}

// 시험용 화면의 소켓 하나 (기본: 토픽): 붙어서 온 메시지를 하나씩 읽는다
struct Browser {
  // 받는 버퍼를 작게 (느린 화면): 커널이 대신 받아 두지 않게
  explicit Browser(std::uint16_t port, const std::string& path = topic_path()) : client(port, authority(), 65536) {
    client.send("GET " + path + " HTTP/1.1\r\nHost: localhost\r\nUpgrade: websocket\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n\r\n");
    client.wait(5000);
    for (std::string head; head.find("\r\n\r\n") == std::string::npos;) head += client.take(1);
    std::this_thread::sleep_for(std::chrono::milliseconds(200));  // 101 을 보낸 뒤에 받는 목록에 든다
  }
  // 프레임 하나의 몸. 조용하면 ""
  std::string next() {
    const std::string head = client.take(2);
    if (head.empty()) return {};
    std::size_t size = static_cast<std::uint8_t>(head[1]);
    if (size >= 126) {
      const std::string more = client.take(size == 126 ? 2 : 8);
      size = 0;
      for (const char c : more) size = size << 8 | static_cast<std::uint8_t>(c);
    }
    const std::string body = client.take(size);
    bytes += body.size();
    return body;
  }
  void say(const std::string& text, int first = 0x81) {  // first: 끝 표시 (0x80) 와 opcode
    std::string frame{static_cast<char>(first), static_cast<char>(0x80 | 126), static_cast<char>(text.size() >> 8), static_cast<char>(text.size() & 255), 0, 0, 0, 0};
    frame += text;
    client.send(frame);
  }
  void listen(const std::string& topics, bool fresh = false) { say(R"({"type":"listen","fresh":)" + std::string(fresh ? "true" : "false") + R"(,"topics":[)" + topics + "]}"); }
  // 조용해질 때까지 읽어 합친 것들: 토픽 이름 + 첫 바이트 (번호). app.js 의 joinPart 와 같은 규칙
  std::vector<std::string> gather() {
    client.wait(400);
    std::vector<std::string> out;
    std::string joined;
    std::uint32_t number = 0;
    for (std::string body = next(); !body.empty(); body = next()) {
      largest = std::max(largest, body.size());
      if (body[0] == '{') {
        out.push_back(body);
        continue;
      }
      if (static_cast<std::uint8_t>(body[0]) == 100) {
        const auto u32 = [&](std::size_t at) { std::uint32_t v = 0; std::memcpy(&v, body.data() + at, 4); return v; };
        if (u32(5) == 0) joined.clear(), number = u32(1);
        if (number != u32(1) || joined.size() != u32(5)) continue;
        joined += body.substr(13);
        if (joined.size() < u32(9)) continue;
        body = joined;
      }
      const std::size_t length = static_cast<std::uint8_t>(body[1]);
      const std::string topic = body.substr(3, length);
      const char mark = body[3 + length + 1];
      assert(std::all_of(body.begin() + static_cast<std::ptrdiff_t>(3 + length + 1), body.end(), [&](char c) { return c == mark; }));  // 옛것과 새것이 섞이지 않는다
      out.push_back(topic.substr(0, topic.find('\0')) + std::to_string(mark));
    }
    return out;
  }
  WebClient client;
  std::size_t bytes = 0, largest = 0;
};

void publish(HttpServer& server, const std::string& name, std::uint8_t number, std::size_t size) {
  const std::string topic = name + '\0' + "robot#0123456789abcdef";
  std::vector<std::uint8_t> frame{srf_engine::net::kFrameTopic, static_cast<std::uint8_t>(topic.size()), 0};
  frame.insert(frame.end(), topic.begin(), topic.end());
  frame.push_back(21);
  frame.resize(frame.size() + size, number);
  server.topics().broadcast_binary(std::move(frame));
}

using Got = std::vector<std::string>;

// 느린 브라우저 (받지 않는 동안 영상 · tf 가 밀린다) 도 KEEP_ALL 토픽 (불러온 지도의 면: 390 만 면 = 1.7 MB × 27 장) 은 하나도 빠짐없이 차례로 받는다
void slow_browser_loses_no_part_with_parts() {
  HttpServer server("127.0.0.1", 0, {SRF_VIZ_WEB_ROOT}, {});
  server.topics().set_keep_all("map_mesh_loaded", true);
  start(server);
  Browser browser(server.port());
  Got sent;
  for (int part = 0; part < 27; ++part) {
    publish(server, "map_mesh_loaded", static_cast<std::uint8_t>(part), part % 5 == 4 ? 1000 : 1'700'000);  // 작은 것도 큰 것 뒤에 차례대로
    sent.push_back("map_mesh_loaded" + std::to_string(part));
    for (int i = 0; i < 40; ++i) publish(server, "imu/data", 0, 200);
  }
  auto got = browser.gather();
  std::erase_if(got, [](const std::string& one) { return one.starts_with("imu"); });
  assert(got == sent);
}

// 한 App 의 여러 노드가 같은 순간에 낸 /tf (관절 · map → odom · odom → base_footprint) 는 하나도 빠지지 않는다
void tf_of_every_node_arrives() {
  HttpServer server("127.0.0.1", 0, {SRF_VIZ_WEB_ROOT}, {});
  start(server);
  Browser browser(server.port());
  Got sent;
  for (std::uint8_t node = 1; node <= 30; ++node) {
    publish(server, "tf", node, 200);
    sent.push_back("tf" + std::to_string(node));
  }
  assert(browser.gather() == sent);
}

// 크롬은 128 KB 넘는 메시지를 나눠 보낸다: 이어서 하나로 받고 (사이에 핑이 끼어도), 차례가 틀리면 끊는다
void a_message_in_pieces_arrives_whole() {
  srf_engine::Context context;
  WebRpc rpc(context);
  std::string got;
  rpc.add_service("say", [&got](const srf_engine::Json& params) {
    got = params["text"].as_string();
    return srf_engine::Json::object();
  });
  rpc.start();
  HttpServer server("127.0.0.1", 0, {SRF_VIZ_WEB_ROOT}, {}, {}, &rpc);
  start(server);
  Browser browser(server.port(), "/ws/service?page=" + new_page());
  const std::string head = R"({"id":1,"method":"say","params":{"text":")", tail = "\"}}", a(60000, 'a'), b(60000, 'b'), c(60000, 'c');
  const auto answered = [&browser] { return browser.next().find("\"ok\":true") != std::string::npos; };
  browser.say(head + a, 0x01), browser.say(b, 0x00), browser.say("ping", 0x89), browser.say(c + tail, 0x80);
  assert(browser.next() == "ping" && answered() && got == a + b + c);
  browser.say(head + "whole" + tail);
  assert(answered() && got == "whole");
  browser.say("not json");
  assert(browser.next().find("invalid JSON") != std::string::npos);
  browser.say("no start", 0x80);
  browser.client.wait(2000);
  assert(browser.client.take(1).empty() && got == "whole");
}

// 큰 답 (add_message): 부른 브라우저에게만, 그동안 다른 명령은 기다리지 않는다. 실패는 까닭과 함께 글로
void a_big_answer_reaches_only_the_browser_that_asked() {
  srf_engine::Context context;
  WebRpc rpc(context);
  std::atomic<bool> go{false};
  rpc.add_message_service("big", [&go](const srf_engine::Json& params) {
    while (!go) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    if (params["fail"].as_bool()) throw std::runtime_error("no server");
    return WebRpc::Message{"node/mesh", static_cast<srf_engine::net::Kind>(1), std::vector<std::uint8_t>(3'000'000, 1)};
  });
  rpc.add_service("quick", [&go](const srf_engine::Json&) {
    go = true;
    return srf_engine::Json::object();
  });
  rpc.start();
  HttpServer server("127.0.0.1", 0, {SRF_VIZ_WEB_ROOT}, {}, {}, &rpc);
  start(server);
  {
    Browser asks(server.port(), "/ws/service?page=" + new_page()), other(server.port(), "/ws/service?page=" + new_page());
    asks.say(R"({"id":16843009,"method":"big","params":{},"app":"robot#0123456789abcdef"})");  // 번호의 네 바이트도 1 (gather 가 본문이 한 값인지 본다)
    asks.say(R"({"id":2,"method":"big","params":{"fail":true}})");
    asks.say(R"({"id":3,"method":"quick","params":{}})");
    auto got = asks.gather();
    assert(got.size() == 3 && got[0].find("\"id\":3") != std::string::npos);
    std::sort(got.begin(), got.end());
    assert(got[0] == "node/mesh1");
    assert(std::any_of(got.begin(), got.end(), [](const std::string& one) { return one.find("no server") != std::string::npos && one.find("\"id\":2") != std::string::npos; }));
    assert(other.gather().empty());
  }
  rpc.shutdown();
}

// 고른 동안만 듣는 토픽: 듣는 화면에게만 한 번, 이미 받은 그대로면 다시 주지 않고, 안 듣는 사이 바뀌면 바뀌었다고만
void on_demand_topic_reaches_only_the_browsers_that_listen() {
  HttpServer server("127.0.0.1", 0, {SRF_VIZ_WEB_ROOT}, {});
  server.topics().set_latched("splats", true);
  server.topics().set_on_demand("splats");
  start(server);
  constexpr std::size_t kBig = 6'000'000;
  Browser first(server.port()), second(server.port());
  first.listen(R"("splats")");
  std::this_thread::sleep_for(std::chrono::milliseconds(100));
  publish(server, "splats", 1, kBig);
  assert(first.gather() == Got{"splats1"} && first.largest <= 64 * 1024 + 13);
  assert(second.gather().empty() && second.bytes == 0);  // 고르기 전에는 한 바이트도
  second.listen(R"("splats")");
  assert(second.gather() == Got{"splats1"});
  assert(first.gather().empty());
  first.listen("");
  first.listen(R"("splats")");  // 화면이 들고 있는 그대로다
  assert(first.gather().empty());
  first.listen("");
  assert(first.gather().empty());
  publish(server, "splats", 2, kBig);  // 지도를 바꿨다
  assert(second.gather() == Got{"splats2"});
  const auto told = first.gather();
  assert(told.size() == 1 && told[0].find("changed") != std::string::npos && told[0].find(R"("topic":"splats")") != std::string::npos);
  first.listen(R"("splats")");
  assert(first.gather() == Got{"splats2"});
  first.listen(R"("splats")", true);  // 받은 것을 비웠다
  assert(first.gather() == Got{"splats2"});
  server.topics().forget("splats");
  Browser late(server.port());
  late.listen(R"("splats")");
  assert(late.gather().empty());
}

// 화면들이 고른 App 을 합쳐 알린다. 떠난 화면의 것은 빠지고, 알린 화면이 하나도 없으면 그대로 둔다
void picked_apps_of_the_browsers_are_joined() {
  using Names = std::vector<std::string>;
  HttpServer server("127.0.0.1", 0, {SRF_VIZ_WEB_ROOT}, {});
  std::mutex mutex;
  Names picked{"nobody told"};
  server.topics().set_picked_handler([&](const Names& names) { std::lock_guard<std::mutex> lock(mutex); picked = names; });
  start(server);
  const auto told = [&](const Names& want) {
    for (int i = 0; i < 300; ++i, std::this_thread::sleep_for(std::chrono::milliseconds(10)))
      if (std::lock_guard<std::mutex> lock(mutex); picked == want) return true;
    return false;
  };
  Browser first(server.port());
  first.say(R"({"type":"apps","names":[]})");
  first.say(R"({"type":"apps","names":"pak"})");
  first.say(R"({"type":"apps","names":["pak",3,"","pak#zz","/.*/"]})");
  assert(told({"pak"}));
  {
    Browser second(server.port());
    second.say(R"({"type":"apps","names":["pa23"]})");
    assert(told({"pa23", "pak"}));
  }
  assert(told({"pak"}));
  first.say(R"({"type":"apps","names":["pa23"]})");
  assert(told({"pa23"}));
}

// 느린 화면: 큰 것의 조각 사이에 작은 토픽이 오고, 보내는 중에 바뀐 latched 는 새 것만 온전히 온다. 보내다 그만 들으면 그 뒤 다시 들을 때 처음부터
void big_message_lets_small_topics_through() {
  HttpServer server("127.0.0.1", 0, {SRF_VIZ_WEB_ROOT}, {});
  server.topics().set_latched("splats", true);
  server.topics().set_on_demand("splats");
  start(server);
  constexpr std::size_t kBig = 20'000'000;
  Browser browser(server.port());
  browser.listen(R"("splats")");
  std::this_thread::sleep_for(std::chrono::milliseconds(100));
  publish(server, "splats", 1, kBig);
  std::this_thread::sleep_for(std::chrono::milliseconds(200));  // 보내는 중 (아직 아무것도 안 읽었다)
  publish(server, "cmd", 7, 20);
  publish(server, "splats", 2, kBig);
  assert((browser.gather() == Got{"cmd7", "splats2"}));
  assert(browser.bytes < kBig + 8'000'000);  // 옛 것을 끝까지 보내지 않았다
  publish(server, "splats", 3, kBig);
  std::this_thread::sleep_for(std::chrono::milliseconds(200));
  browser.listen("");
  std::this_thread::sleep_for(std::chrono::milliseconds(100));
  const auto stopped = browser.gather();
  assert(stopped.size() == 1 && stopped[0].find("changed") != std::string::npos);
  browser.listen(R"("splats")");
  assert(browser.gather() == Got{"splats3"});
}

// 한 화면의 소켓 셋: 서비스와 액션은 한 줄로 돌고, 토픽 소켓이 막혀 있어도 멈춤은 나가며, 그 뒤에 늦게 온 움직임은 로봇에게 가지 않는다
void three_sockets_of_a_page_keep_their_turn() {
  srf_engine::Context context;
  WebRpc rpc(context);
  std::mutex mutex;
  Got done;
  const auto note = [&](const std::string& what) { std::lock_guard<std::mutex> lock(mutex); done.push_back(what); };
  const auto does = [&note](const std::string& what, int ms = 0) {
    return [&note, what, ms](const srf_engine::Json&) {
      std::this_thread::sleep_for(std::chrono::milliseconds(ms));
      note(what);
      return srf_engine::Json::object();
    };
  };
  rpc.add_service("execute", does("execute", 100));
  rpc.add_stop_service("arm/stop", does("stop"));
  rpc.start();
  HttpServer server("127.0.0.1", 0, {SRF_VIZ_WEB_ROOT}, [&](const srf_engine::net::Frame& frame) { note(frame.topic); }, {}, &rpc);
  start(server);
  const auto until = [&](const Got& want) {
    for (int i = 0; i < 300; ++i, std::this_thread::sleep_for(std::chrono::milliseconds(10)))
      if (std::lock_guard<std::mutex> lock(mutex); done.size() >= want.size()) return done == want;
    return false;
  };
  const auto call = [](const std::string& method, const std::string& sent) { return R"({"id":1,"method":")" + method + R"(","params":{},"lang":"en","sent":[)" + sent + "]}"; };
  const auto frame = [](const std::string& topic, bool moves) {
    auto body = srf_engine::net::encode_body({srf_engine::net::kFramePublish, topic, srf_engine::net::Kind::String, {0, 0, 0, 0}});
    if (moves) body.insert(body.begin(), kWebMoves);
    return std::string(body.begin(), body.end());
  };
  const std::string page = "?page=" + new_page();
  auto service = std::make_unique<Browser>(server.port(), "/ws/service" + page);
  Browser action(server.port(), "/ws/action" + page), topic(server.port(), "/ws/topic" + page);
  action.say(call("execute", "0,0,0"));
  std::this_thread::sleep_for(std::chrono::milliseconds(30));
  service->say(call("arm/stop", "0,0,1"));  // 앞의 것이 도는 동안에 와도 그 뒤다
  assert(until({"execute", "stop"}));
  action.say(call("execute", "3,1,1"));  // 토픽 셋을 먼저 보냈는데 아직 안 왔다
  service->say(call("arm/stop", "3,1,2"));
  assert(until({"execute", "stop", "stop"}));
  std::string answer;
  while (answer.find("before a stop") == std::string::npos) assert(!(answer = action.next()).empty());
  topic.say(frame("late", true), 0x82), topic.say(frame("zero", false), 0x82), topic.say(frame("late", true), 0x82), topic.say(frame("new", true), 0x82);
  assert(until({"execute", "stop", "stop", "zero", "new"}));
  // 같은 자리를 또 차지하지 못하고, 하나가 끊기면 나머지도 끊긴다
  assert(http(server.port(), "GET /ws/service" + page, "Host: localhost\r\nUpgrade: websocket\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n").find(" 400 ") != std::string::npos);
  service.reset();
  const auto left = std::chrono::steady_clock::now();
  while (!action.next().empty()) {}
  while (!topic.next().empty()) {}
  assert(std::chrono::steady_clock::now() - left < std::chrono::seconds(2));  // 조용한 것 (5 초를 기다린다) 이 아니라 끊긴 것이다
}

void suite() {
  three_sockets_of_a_page_keep_their_turn();
  slow_browser_loses_no_part_with_parts();
  tf_of_every_node_arrives();
  a_message_in_pieces_arrives_whole();
  a_big_answer_reaches_only_the_browser_that_asked();
  on_demand_topic_reaches_only_the_browsers_that_listen();
  big_message_lets_small_topics_through();
  picked_apps_of_the_browsers_are_joined();
  late_browser_gets_every_tf_static_of_an_app();
  only_the_pin_page_is_served_before_login();
  wrong_pins_wait_longer_but_open_sessions_stay();
  // 레지스트리: 추가 순서, 같은 id는 자리 그대로 바꾼다, JS 전용 add(name, title, module).
  VizWebPluginRegistry registry;
  register_web_plugins(registry, {"diagnostics", "apps", "teleop"});  // teleop 은 srf-teleop 것이다: 모르는 id 는 넘어간다
  registry.add("apps", "Robots", "/plugins/robots.js");
  auto probe = std::make_shared<Probe>();
  registry.add("probe", [probe] { return std::make_unique<ProbePlugin>(probe); });
  assert((registry.ids() == std::vector<std::string>{"diagnostics", "apps", "probe"}));
  assert(registry.create("apps")->info().module == "/plugins/robots.js");
  assert(registry.create("nope") == nullptr);

  std::vector<std::unique_ptr<IVizWebPlugin>> plugins;
  plugins.push_back(registry.create("diagnostics"));
  assert(manifest_json(plugins) == R"([{"name":"diagnostics","title":"Diagnostics","module":"/plugins/diagnostics.js"}])");

  // configure()가 initialize()에서 불리고, 플러그인 www 폴더가 코어 www보다 먼저 서빙된다.
  const auto folder = std::filesystem::temp_directory_path() / "srf_viz_web_test_www";
  std::filesystem::create_directories(folder / "plugins");
  std::ofstream(folder / "plugins" / "probe.js") << "export default { probe: () => ({}) }; // probe";
  probe->folder = folder.string();

  srf_engine::Context context;
  VizWebOptions options;
  options.bind_address = "127.0.0.1";
  options.port = 0;
  options.robot_host.clear();
  options.https_folder = g_https;
  VizWeb web(options, registry, context);
  std::string error;
  assert(web.initialize(error));
  assert(probe->configured);
  const std::string script = http_get(web.port(), "/plugins/probe.js");
  assert(script.find("200 OK") != std::string::npos && script.find("// probe") != std::string::npos);
  const std::string manifest = http_get(web.port(), "/plugins.json");
  assert(manifest.find(R"("name":"probe")") != std::string::npos && manifest.find("/plugins/robots.js") != std::string::npos);
  const std::string texts = http_get(web.port(), "/lang.json");  // 화면의 글: 언어마다
  assert(texts.find("\"en\":{") != std::string::npos && texts.find("\"srf-viz.common.targets\":\"대상\"") != std::string::npos && texts.find("\"srf-viz.common.targets\":\"Targets\"") != std::string::npos);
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

  // /package/<패키지>/<경로>: App 의 packages 표 (Context::Options::packages) 로 URDF 메시를 준다 — 패키지 폴더 밖은 막는다
  {
    const auto root = std::filesystem::temp_directory_path() / "srf_viz_web_test_package";
    std::filesystem::create_directories(root / "demo" / "meshes");
    std::ofstream(root / "demo" / "meshes" / "part.stl", std::ios::binary) << "solid part";
    std::ofstream(root / "secret.txt") << "secret";
    srf_engine::Context::Options package_options;
    package_options.packages = {{"demo", (root / "demo").string()}};
    srf_engine::Context package_context(package_options);
    VizWeb served(options, registry, package_context);
    assert(served.initialize(error));
    const std::string mesh = http_get(served.port(), "/package/demo/meshes/part.stl");
    assert(mesh.find("200 OK") != std::string::npos && mesh.find("solid part") != std::string::npos);
    assert(http_get(served.port(), "/package/demo/../secret.txt").find("400") != std::string::npos);
    assert(http_get(served.port(), "/package/demo//etc/passwd").find("400") != std::string::npos);
    assert(http_get(served.port(), "//etc/passwd").find("400") != std::string::npos);  // 정적 파일도 절대 경로로 못 나간다
    assert(http_get(served.port(), "x/etc/passwd").find("400") != std::string::npos);
    assert(http_get(served.port(), "/package/other/meshes/part.stl").find("404") != std::string::npos);
    assert(http_get(served.port(), "/package/demo/").find("404") != std::string::npos);
    assert(http_get(served.port(), "/package/demo/meshes").find("404") != std::string::npos);  // 폴더
    std::filesystem::remove_all(root);
  }

  context_link_status_outlives_an_error();
  context_link_send_reaches_only_the_chosen_app();
  context_link_send_by_id_tag_splits_same_named_apps();
  web_rpc_app_routes_service_calls_to_that_app();
}

}  // namespace

int main() {
  web_page_tests();
  web_stop_tests();
  web_action_tests();
  suite();
  VizWebOptions broken;
  broken.port = 0;
  broken.https_folder = "/nowhere";  // 켜라 한 HTTPS 를 못 켜면 HTTP 로 뜨지 않고 끝난다
  srf_engine::Context context;
  std::string error;
  assert(!VizWeb(broken, VizWebPluginRegistry(), context).initialize(error) && !error.empty());
#ifdef SRF_VIZ_WEB_TEST_TLS
  g_https = make_test_certificate();
  suite();
  test_tls(g_https);
  std::filesystem::remove_all(g_https);
#else
  assert(error.find("OpenSSL") != std::string::npos);
#endif
  std::printf("all tests passed (viz_web)\n");
  return 0;
}
