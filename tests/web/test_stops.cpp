// 멈춤이 마지막 말이다, 진짜 소켓 셋과 WebRpc 의 줄로: 줄에 선 시작 · 다른 화면의 E-STOP · 닫히는 화면 · 꽉 찬 줄 · 막힌 발행. 읽지 않는 화면도
#undef NDEBUG
#include "web/test_stops.hpp"

#include <atomic>
#include <cassert>
#include <chrono>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "srf_engine/context.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/net/net_protocol.hpp"
#include "srf_engine/node.hpp"
#include "srf_viz/web/http_server.hpp"
#include "srf_viz/web/viz_web.hpp"
#include "srf_viz/web/web_rpc.hpp"
#include "srf_viz/web/websocket.hpp"
#include "support/web_client.hpp"
#include "web/channel/topic_channel.hpp"
#include "web/channel/web_socket_session.hpp"
#include "web/connection/connection.hpp"
#include "web/test_page.hpp"

using namespace srf_viz::web;
using srf_engine::Json;

namespace {

template <class Condition>
bool within(int ms, Condition condition) {
  for (const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms); !condition();) {
    if (std::chrono::steady_clock::now() > until) return false;
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  return true;
}

// 화면의 소켓 하나
struct Line {
  Line(std::uint16_t port, const std::string& name, const std::string& page, int receive_buffer = 0) : client(port, "", receive_buffer) {
    client.wait(3000);
    client.send("GET /ws/" + name + "?page=" + page + " HTTP/1.1\r\nHost: localhost\r\nUpgrade: websocket\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n\r\n");
    for (std::string head; head.find("\r\n\r\n") == std::string::npos;) {
      const std::string byte = client.take(1);
      assert(!byte.empty());
      head += byte;
    }
  }
  void say(const std::string& body, char opcode) {
    client.send(std::string{static_cast<char>(0x80 | opcode), static_cast<char>(0x80 | 126), static_cast<char>(body.size() >> 8), static_cast<char>(body.size() & 255), 0, 0, 0, 0} + body);
  }
  void call(int id, const std::string& method, const std::string& sent = "0,0,0") { say(R"({"id":)" + std::to_string(id) + R"(,"method":")" + method + R"(","params":{},"sent":[)" + sent + "]}", 1); }
  void publish(const std::string& topic, bool moves) {
    const auto body = srf_engine::net::encode_body({srf_engine::net::kFramePublish, topic, srf_engine::net::Kind::String, {1, 0, 'x'}});
    say((moves ? std::string(1, static_cast<char>(kWebMoves)) : std::string()) + std::string(body.begin(), body.end()), 2);
  }
  // 다음 답. 조용하면 없다
  std::optional<Json> answer() {
    const std::string head = client.take(2);
    if (head.empty()) return std::nullopt;
    std::size_t size = static_cast<std::uint8_t>(head[1]);
    if (size == 126) {
      const std::string more = client.take(2);
      size = static_cast<std::uint8_t>(more[0]) << 8 | static_cast<std::uint8_t>(more[1]);
    }
    return Json::parse(client.take(size));
  }
  // 이 번호의 답이 올 때까지 읽는다
  std::optional<Json> answered(int id) {
    while (const auto one = answer())
      if ((*one)["id"].as_int() == id) return one;
    return std::nullopt;
  }
  bool done(int id) {
    const auto one = answered(id);
    assert(one);
    return (*one)["ok"].as_bool();
  }
  WebClient client;
};

struct Screen {
  explicit Screen(std::uint16_t port, std::string page = new_page()) : service(std::in_place, port, "service", page), action(std::in_place, port, "action", page), topic(std::in_place, port, "topic", page) {}
  std::optional<Line> service, action, topic;
};

// 게이트웨이 하나: slow 줄이나 보통 줄을 막아 둘 수 있고, 무엇이 돌았는지 센다
struct Gateway {
  Gateway() {
    const auto counts = [](std::atomic<int>& count) { return [&count](const Json&) { return ++count, Json::object(); }; };
    const auto holds = [this](const Json&) { return holding = true, open.wait(), Json::object(); };
    rpc.add_service("hold", holds);
    rpc.add_service("hold_slow", holds, true);
    rpc.add_service("start", counts(started));
    rpc.add_service("start_slow", counts(started), true);
    rpc.add_stop_service("stop", counts(stopped));
    rpc.add_stop_service("halt", counts(halted));
    rpc.add_stop_service("e_stop/press", counts(pressed));
    rpc.add_service("e_stop/state", [](const Json&) { return Json::object(); });  // 줄을 서지 않는다: 답이 오면 앞의 것이 다 왔다
    rpc.start();
    server.start();
  }
  ~Gateway() { let_go(); }
  void let_go() { if (!std::exchange(gone, true)) latch.set_value(); }

  std::promise<void> latch;
  const std::shared_future<void> open = latch.get_future().share();
  bool gone = false;
  std::atomic<bool> holding{false}, publishing{false};
  std::atomic<int> started{0}, stopped{0}, halted{0}, pressed{0}, moves{0}, zeros{0};
  std::atomic<int> stopped_at_move{-1};
  srf_engine::Context context;
  WebRpc rpc{context};
  HttpServer server{"127.0.0.1", 0, {}, [this](const srf_engine::net::Frame& frame) {
                      if (frame.topic == "order") publishing = true, open.wait(), stopped_at_move = stopped.load();  // KEEP_ALL 이 막힌 것처럼
                      ++(frame.topic == "zero" ? zeros : moves);
                    }, {}, &rpc};
};

// 답 없는 App 때문에 밀린 slow 줄의 시작 → 다른 줄로 먼저 끝난 멈춤 → 이제 시작의 차례: 돌지 않는다
void a_start_in_the_line_does_not_run_after_a_stop() {
  Gateway gateway;
  Screen one(gateway.server.port());
  one.service->call(1, "hold_slow");
  assert(within(2000, [&] { return gateway.holding.load(); }));
  one.service->call(2, "start_slow");
  one.service->call(3, "stop");
  assert(one.service->done(3) && gateway.stopped == 1);
  one.service->call(4, "start_slow");  // 멈춘 뒤에 다시 시킨 것
  gateway.let_go();
  assert(!one.service->done(2));
  assert(one.service->done(4) && gateway.started == 1);
}

// E-STOP 은 모든 화면의 것: 다른 화면이 줄에 세운 것도, 아직 제 토픽을 기다리던 것도 돌지 않는다
void an_e_stop_is_for_every_screen() {
  Gateway gateway;
  Screen driver(gateway.server.port()), other(gateway.server.port());
  driver.service->call(1, "hold_slow");
  assert(within(2000, [&] { return gateway.holding.load(); }));
  driver.service->call(2, "start_slow");
  driver.action->call(3, "start", "1,2,0");
  std::this_thread::sleep_for(std::chrono::milliseconds(100));  // 두 화면 사이에는 온 차례뿐이다
  other.service->call(1, "e_stop/press");
  assert(other.service->done(1));
  driver.topic->publish("zero", false);
  assert(!driver.action->done(3));
  gateway.let_go();
  assert(!driver.service->done(2) && gateway.started == 0);
  driver.service->call(4, "start", "1,2,1");
  assert(driver.service->done(4) && gateway.started == 1);
}

// 탭을 닫을 때 소켓은 차례 없이 끊긴다. 먼저 끊긴 것이 있어도 마지막 멈춤과 0 은 온다. 새로 움직이는 것은 아니다
void the_last_words_of_a_page_that_leaves_arrive() {
  Gateway gateway;
  {
    Screen one(gateway.server.port());
    one.topic.reset();
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    one.service->call(1, "start");
    one.service->call(2, "e_stop/press");
    one.action->call(3, "stop");
  }
  assert(within(2000, [&] { return gateway.pressed == 1 && gateway.stopped == 1; }));
  {
    Screen one(gateway.server.port());
    one.service.reset();
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    one.topic->publish("drive", true);
    one.topic->publish("zero", false);
  }
  assert(within(2000, [&] { return gateway.zeros == 1; }));
  assert(gateway.started == 0 && gateway.moves == 0);
  // 나머지가 끊기지 않아도 오래 붙들지 않는다
  Screen one(gateway.server.port());
  one.topic.reset();
  const auto left = std::chrono::steady_clock::now();
  char byte = 0;
  assert(one.service->client.receive(&byte, 1) == 0 && std::chrono::steady_clock::now() - left < std::chrono::milliseconds(2000));
}

// 줄이 꽉 차도 멈춤은 남고, 못 하는 것에는 답한다
void a_full_line_keeps_the_stop_and_answers_the_rest() {
  Gateway gateway;
  Screen one(gateway.server.port());
  one.service->call(1, "hold");
  assert(within(2000, [&] { return gateway.holding.load(); }));
  one.service->call(2, "stop");
  constexpr int kLast = 302;
  for (int i = 3; i <= kLast; ++i) one.service->call(i, "start");
  one.service->call(kLast + 1, "e_stop/state");
  int refused = 0;
  for (int answers = 0; answers < kLast + 1; ++answers) {
    const auto answer = one.service->answer();
    assert(answer);
    if ((*answer)["id"].as_int() == kLast + 1) gateway.let_go();
    refused += !(*answer)["ok"].as_bool();
  }
  assert(gateway.stopped == 1 && refused == kLast - 1 - 256 && gateway.started == 255);
}

// 발행이 막혀 있어도 E-STOP 은 바로 간다. 다른 멈춤은 그 발행 뒤에: 나가던 것이 멈춤을 넘어가지 않게
void an_e_stop_does_not_wait_for_a_blocked_publish() {
  Gateway gateway;
  Screen one(gateway.server.port());
  one.topic->publish("order", true);
  assert(within(2000, [&] { return gateway.publishing.load(); }));
  one.service->call(1, "stop", "1,0,0");
  one.service->call(2, "start", "1,1,0");
  one.service->call(3, "e_stop/press", "1,2,0");
  assert(within(1000, [&] { return gateway.pressed == 1; }));
  assert(gateway.stopped == 0);
  gateway.let_go();
  assert(within(1000, [&] { return gateway.stopped == 1; }));
  assert(gateway.stopped_at_move == 0 && gateway.started == 0);
}

// 손님이 보낸 틀린 것 (있는 토픽에 다른 종류, 틀린 App 글) 은 버릴 뿐이다: 서버도 그 화면도 그대로이고 E-STOP 이 답한다
void a_wrong_message_does_not_end_the_server() {
  srf_engine::Context context;
  srf_engine::Node node(context, "robot");
  std::atomic<int> heard{0};
  const auto subscription = node.subscribe<srf_engine::msgs::Twist>("order", [&heard](const srf_engine::msgs::Twist&) { ++heard; });
  VizWebOptions options;
  options.bind_address = "127.0.0.1";
  options.port = 0;
  options.robot_host.clear();
  VizWeb web(options, VizWebPluginRegistry(), context);
  std::string error;
  assert(web.initialize(error));
  Screen one(web.port());
  one.topic->publish("order", true);  // 글을 Twist 의 토픽에
  one.topic->publish("order", false);
  one.topic->publish(std::string("order") + '\0' + "/tg(", true);
  one.service->call(1, "e_stop/press", "3,0,0");
  assert(one.service->answered(1));
  one.service->call(2, "topic/list", "3,1,0");  // 셋을 다 읽은 뒤에 돈다
  assert(one.service->done(2) && heard == 0);
}

// 발행이 던져도 기다리던 멈춤은 돌고, 그 화면만 끊긴다
void a_throwing_publish_ends_only_its_page() {
  srf_engine::Context context;
  WebRpc rpc(context);
  std::atomic<int> stopped{0};
  std::atomic<bool> publishing{false}, go{false};
  rpc.add_stop_service("stop", [&](const Json&) { return ++stopped, Json::object(); });
  rpc.start();
  HttpServer server("127.0.0.1", 0, {}, [&](const srf_engine::net::Frame&) {
    publishing = true;
    while (!go) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    throw std::runtime_error("no");
  }, {}, &rpc);
  server.start();
  Screen one(server.port()), other(server.port());
  one.topic->publish("order", true);
  assert(within(2000, [&] { return publishing.load(); }));
  one.service->call(1, "stop", "1,0,0");
  std::this_thread::sleep_for(std::chrono::milliseconds(100));
  assert(stopped == 0);
  go = true;
  assert(within(1000, [&] { return stopped == 1; }));
  char byte = 0;
  assert(one.topic->client.receive(&byte, 1) <= 0);
  other.service->call(1, "stop");
  assert(other.service->done(1));
}

// 멈춤만으로 찬 줄: 같은 멈춤은 앞에 선 것이 대신하고, 다른 멈춤은 선다. 시작은 거절된다
void a_line_of_stops_ends() {
  Gateway gateway;
  Screen one(gateway.server.port());
  one.service->call(1, "hold");
  assert(within(2000, [&] { return gateway.holding.load(); }));
  for (int i = 2; i <= 301; ++i) one.service->call(i, "stop");
  one.service->call(302, "halt");
  one.service->call(303, "start");
  one.service->call(304, "e_stop/state");
  int refused = 0;
  for (int answers = 0; answers < 304; ++answers) {
    const auto answer = one.service->answer();
    assert(answer);
    if ((*answer)["id"].as_int() == 304) gateway.let_go();
    refused += !(*answer)["ok"].as_bool();
  }
  assert(gateway.stopped == 256 && gateway.halted == 1 && gateway.started == 0 && refused == 45);
}

// 막힌 발행 뒤에 쌓이는 멈춤도
void stops_behind_a_blocked_publish_end() {
  Gateway gateway;
  Screen one(gateway.server.port());
  one.topic->publish("order", true);
  assert(within(2000, [&] { return gateway.publishing.load(); }));
  for (int i = 1; i <= 300; ++i) one.service->call(i, "stop", "1,0,0");
  for (int i = 257; i <= 300; ++i) {
    const auto answer = one.service->answer();
    assert(answer && (*answer)["id"].as_int() == i && !(*answer)["ok"].as_bool());
  }
  assert(gateway.stopped == 0);
  gateway.let_go();
  assert(within(2000, [&] { return gateway.stopped == 256; }));
}

// 화면이 한동안 읽지 않아 진행이 넘쳐도, 답과 끝은 남는다
void an_end_outlives_the_feedback() {
  Gateway gateway;
  std::atomic<int> told{0};
  gateway.rpc.add_action("talk", [&](const Json&, const WebRpc::Feedback& feedback) -> WebRpc::Goal {
    Json much = Json::object();
    much["text"] = std::string(60000, 'x');
    for (int i = 0; i < 400; ++i) feedback(much);
    ++told;
    Json answer = Json::object();
    answer["accepted"] = true;
    return {answer, [] { return std::optional(Json::object()); }};
  });
  Line page(gateway.server.port(), "action", new_page(), 4096);
  page.call(1, "talk");
  page.call(2, "talk");
  assert(within(5000, [&] { return told == 2; }));
  int answers = 0, ends = 0;
  while (ends < 2) {
    const auto one = page.answer();
    assert(one);
    answers += (*one)["id"].is_number();
    ends += (*one)["goal"].is_number() && (*one)["ok"].as_bool();
  }
  assert(answers == 2);
}

// 화면이 읽지 않는 사이 "받는 중" 이 넘쳐도, 그 앞의 tf_static 과 끝났다는 글은 남는다
void news_does_not_push_out_what_must_stay() {
  Gateway gateway;
  gateway.server.topics().set_text_on_connect([] { return std::string("hello"); });
  Line page(gateway.server.port(), "topic", new_page(), 4096);
  assert(page.client.take(7).substr(2) == "hello");  // 이제 듣는다
  const std::string news = R"({"type":"incoming","text":")" + std::string(60000, 'x') + "\"}";
  const auto body = srf_engine::net::encode_body({srf_engine::net::kFrameTopic, "tf_static", srf_engine::net::Kind::String, {1, 0, 'x'}});
  for (int i = 0; i < 300; ++i) gateway.server.topics().broadcast_text(news, false);
  gateway.server.topics().broadcast_binary(body);
  for (int i = 0; i < 400; ++i) gateway.server.topics().broadcast_text(news, false);
  gateway.server.topics().broadcast_text(R"({"type":"incoming","items":[]})");
  bool tf = false, end = false;
  while (!end) {
    const std::string head = page.client.take(2);
    assert(!head.empty());
    std::size_t size = static_cast<std::uint8_t>(head[1]);
    if (size == 126) {
      const std::string more = page.client.take(2);
      size = static_cast<std::uint8_t>(more[0]) << 8 | static_cast<std::uint8_t>(more[1]);
    }
    const std::string said = page.client.take(size);
    tf = tf || said.find("tf_static") != std::string::npos;
    end = said.find("items") != std::string::npos;
  }
  assert(tf);
}

// 보내기가 마음대로 안 되는 연결
struct Hard : Connection {
  explicit Hard(std::function<bool()> sends) : Connection(std::make_shared<Socket>(::socket(AF_INET, SOCK_STREAM, 0))), sends_(std::move(sends)) {}
  std::size_t receive(std::uint8_t*, std::size_t) override { return 0; }
  bool send(const std::uint8_t*, std::size_t) override { return sends_(); }
  bool secure() const override { return false; }
  const std::function<bool()> sends_;
};

// 잃으면 안 되는 글로만 큐가 찬 화면은 끊긴다: 하나를 말없이 버리지 않는다
void a_page_that_takes_no_answers_is_disconnected() {
  std::promise<void> go;
  std::atomic<bool> sending{false};
  WebSocketSession session(std::make_shared<Hard>([&, open = go.get_future().share()] { return sending = true, open.wait(), false; }));
  session.send_text("first");
  assert(within(2000, [&] { return sending.load(); }));
  for (int i = 0; i < 4096; ++i) session.send_text("answer");
  for (int i = 0; i < 10; ++i) session.send_text("feedback", false);
  const bool still = session.alive();
  session.send_text("one more");
  const bool after = session.alive();
  go.set_value();
  assert(still && !after);
}

void a_throwing_send_ends_only_its_page() {
  WebSocketSession session(std::make_shared<Hard>([]() -> bool { throw std::runtime_error("no memory"); }));
  session.send_text("answer");
  assert(within(2000, [&] { return !session.alive(); }));
}

}  // namespace

void web_stop_tests() {
  a_line_of_stops_ends();
  stops_behind_a_blocked_publish_end();
  an_end_outlives_the_feedback();
  news_does_not_push_out_what_must_stay();
  a_page_that_takes_no_answers_is_disconnected();
  a_throwing_send_ends_only_its_page();
  a_start_in_the_line_does_not_run_after_a_stop();
  an_e_stop_is_for_every_screen();
  the_last_words_of_a_page_that_leaves_arrive();
  a_full_line_keeps_the_stop_and_answers_the_rest();
  an_e_stop_does_not_wait_for_a_blocked_publish();
  a_wrong_message_does_not_end_the_server();
  a_throwing_publish_ends_only_its_page();
}
