// 액션의 목표 (WebRpc::add_action): 답이 먼저, 그 뒤에 진행과 끝이 그 부르기의 번호로 온다

#include "web/test_actions.hpp"

#undef NDEBUG
#include <atomic>
#include <cassert>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "srf_engine/context.hpp"
#include "srf_engine/util/json.hpp"
#include "srf_viz/web/web_rpc.hpp"

namespace {

using srf_engine::Json;
using srf_viz::web::WebRpc;

// 화면 하나가 들은 것, 온 차례로
class Heard {
 public:
  WebRpc::Reply reply() {
    return [this](std::string text) {
      const std::lock_guard<std::mutex> lock(mutex_);
      all_.push_back(*Json::parse(text));
      cv_.notify_all();
    };
  }
  // count 개가 올 때까지, 많아도 3 초
  std::vector<Json> wait(std::size_t count) {
    std::unique_lock<std::mutex> lock(mutex_);
    cv_.wait_for(lock, std::chrono::seconds(3), [&] { return all_.size() >= count; });
    return all_;
  }

 private:
  std::mutex mutex_;
  std::condition_variable cv_;
  std::vector<Json> all_;
};

Json accepted(bool yes = true) {
  Json answer = Json::object();
  answer["accepted"] = yes;
  return answer;
}

void send(WebRpc& rpc, Heard& page, int id, const std::string& method) { rpc.handle(R"({"id":)" + std::to_string(id) + R"(,"method":")" + method + "\"}", page.reply(), {}); }

void a_goal_is_answered_then_told_about() {
  srf_engine::Context context;
  WebRpc rpc(context);
  std::atomic<bool> there{false};
  WebRpc::Feedback go;  // 로봇이 나중에 말하는 길
  rpc.add_action("go", [&](const Json&, const WebRpc::Feedback& feedback) -> WebRpc::Goal {
    go = feedback;
    return {accepted(), [&]() -> std::optional<Json> {
      if (!there) return std::nullopt;
      Json result = Json::object();
      result["at"] = 3;
      return result;
    }};
  });
  rpc.add_action("fail", [](const Json&, const WebRpc::Feedback&) -> WebRpc::Goal { return {accepted(), []() -> std::optional<Json> { throw std::runtime_error("in a wall"); }}; });
  rpc.add_action("refuse", [](const Json&, const WebRpc::Feedback&) -> WebRpc::Goal { return {accepted(false), {}}; });
  rpc.start();
  Heard page, other;
  send(rpc, page, 7, "go");
  assert(page.wait(1)[0]["result"]["accepted"].as_bool());
  Json near = Json::object();
  near["left"] = 2;
  go(near);
  send(rpc, other, 1, "refuse");
  send(rpc, other, 2, "fail");  // 앞의 목표가 가는 동안에도 된다
  const auto others = other.wait(3);
  assert(others.size() == 3 && others[0]["id"].as_int() == 1 && !others[0]["result"]["accepted"].as_bool());
  assert(others[1]["id"].as_int() == 2 && others[2]["goal"].as_int() == 2 && !others[2]["ok"].as_bool() && others[2]["error"].as_string() == "in a wall");
  assert(page.wait(2).size() == 2);  // 아직 안 끝났다
  there = true;
  const auto all = page.wait(3);
  assert(all.size() == 3 && all[1]["goal"].as_int() == 7 && all[1]["feedback"]["left"].as_int() == 2);
  assert(all[2]["goal"].as_int() == 7 && all[2]["ok"].as_bool() && all[2]["result"]["at"].as_int() == 3);
  assert(other.wait(3).size() == 3);  // 남의 목표는 듣지 않는다
}

// 끝날 때까지 도는 목표 (slow) 도 답은 바로 가고, 다른 명령을 막지 않는다
void a_slow_goal_holds_nothing_up() {
  srf_engine::Context context;
  WebRpc rpc(context);
  std::mutex held;
  std::unique_lock<std::mutex> hold(held);
  rpc.add_action("merge", [&](const Json&, const WebRpc::Feedback&) -> WebRpc::Goal {
    return {accepted(), [&]() -> std::optional<Json> {
      const std::lock_guard<std::mutex> wait(held);
      return Json::object();
    }};
  }, true);
  rpc.add_action("again", [](const Json&, const WebRpc::Feedback&) -> WebRpc::Goal { return {accepted(false), {}}; });
  rpc.add("again", [](const Json&, const WebRpc::Notify&) { return Json("mine"); });  // 나중에 더한 것이 갈아 끼운다
  rpc.start();
  Heard page;
  send(rpc, page, 1, "merge");
  assert(page.wait(1).size() == 1);
  send(rpc, page, 2, "again");
  assert(page.wait(2)[1]["result"].as_string() == "mine");
  hold.unlock();
  assert(page.wait(3)[2]["goal"].as_int() == 1);
}

// 가는 목표가 있어도 닫힌다
void an_open_goal_does_not_keep_the_server() {
  srf_engine::Context context;
  Heard page;
  const auto began = std::chrono::steady_clock::now();
  {
    WebRpc rpc(context);
    rpc.add_action("go", [](const Json&, const WebRpc::Feedback&) -> WebRpc::Goal { return {accepted(), []() -> std::optional<Json> { return std::nullopt; }}; });
    rpc.start();
    send(rpc, page, 1, "go");
    assert(page.wait(1).size() == 1);
  }
  assert(std::chrono::steady_clock::now() - began < std::chrono::seconds(2));
}

}  // namespace

void web_action_tests() {
  a_goal_is_answered_then_told_about();
  a_slow_goal_holds_nothing_up();
  an_open_goal_does_not_keep_the_server();
}
