#pragma once

// 브라우저 <-> 게이트웨이 JSON RPC. 저빈도 명령(지도/파라미터/액션)만 담당한다.
// 실제 처리는 로컬/원격 srf 서비스 호출로 이어진다 (PeerNetwork RPC).

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "srf_engine/net/topic_codec.hpp"
#include "srf_engine/util/json.hpp"

namespace srf_engine {
class Context;
}

namespace srf_viz::web {

class WebRpc {
 public:
  // 같은 브라우저 클라이언트로 보내는 답 · 진행 · 결과.
  using Reply = std::function<void(std::string)>;
  using Handler = std::function<srf_engine::Json(const srf_engine::Json& params)>;
  // 메시지 하나 (수십 MB 일 수 있다) 를 부른 브라우저에게만: 돌려주는 것은 { 어느 토픽의 것인지, 종류, 본문 }. slow 다
  struct Message {
    std::string topic;
    srf_engine::net::Kind kind{};
    std::vector<std::uint8_t> payload;
  };
  using MessageHandler = std::function<Message(const srf_engine::Json& params)>;
  // 액션의 목표 하나. 브라우저 (ActionService.sendGoal) 는 부르기의 답으로 answer 를, 그 뒤에 feedback 과 result 를 받는다
  struct Goal {
    srf_engine::Json answer;  // {accepted, goal_id, error}
    // 끝났으면 그 결과, 아직이면 nullopt, 안 됐으면 까닭을 던진다. answer 가 나간 뒤에 부르기 시작한다 (slow 는 끝날 때까지 돌아도 된다). 비었으면 받아들여지지 않았다
    std::function<std::optional<srf_engine::Json>()> result;
  };
  using Feedback = std::function<void(const srf_engine::Json& feedback)>;
  using GoalHandler = std::function<Goal(const srf_engine::Json& params, const Feedback& feedback)>;
  // 그 답을 보내는 길: 토픽 ("토픽\0이름#id") · 프레임 [u8 kFrameRpcResponse][토픽][u8 종류][u32 rpc 번호][본문]
  using Send = std::function<void(const std::string& topic, std::vector<std::uint8_t> body)>;

  explicit WebRpc(srf_engine::Context& context);
  ~WebRpc();

  WebRpc(const WebRpc&) = delete;
  WebRpc& operator=(const WebRpc&) = delete;

  void add_service(std::string method, Handler handler, bool slow = false);  // slow: 오래 걸린다 (지도 복사 …) — 다른 부르기가 기다리지 않게 따로 도는 스레드에서
  void add_action(std::string method, GoalHandler handler, bool slow = false);  // 목표를 보내는 것. 취소는 add_action_cancel 로 따로
  void add_action_cancel(std::string method, Handler handler);  // 하던 목표를 그만두게 하는 것: add_stop_service 와 같이 앞지른다
  void add_stop_service(std::string method, Handler handler);  // 멈추는 것: 화면이 먼저 보낸 것을 기다리지 않고, 그 가운데 아직 안 한 것은 하지 않는다 (web_page.hpp)
  void add_query_service(std::string method, Handler handler, bool slow = false);  // 로봇을 움직이지 않는 것 (읽기, 화면이 볼 것 고르기): 멈춤이 앞질러도 거절하지 않는다
  void add_message_service(std::string method, MessageHandler handler);  // 브라우저에서는 callService() 의 답이 그 메시지다. 이것도 query 다
  void start();
  void shutdown();

  // 차례대로 · 차례대로이되 거절하지 않는다 · 바로 (E-STOP 의 상태와 풀기: 기다리지도 막지도 않는다) · 멈춤 · E-STOP 누르기 (모든 화면의 멈춤)
  enum class Turn { InOrder, Query, AtOnce, Stop, EStop };
  [[nodiscard]] Turn turn_of(const std::string& method) const;
  using Still = std::function<bool()>;
  // 지금부터 어느 화면도 E-STOP 을 누르지 않은 동안 true
  [[nodiscard]] Still until_e_stop() const;

  // 브라우저가 보낸 글. nullopt = 읽지 못했다고 답했다
  static std::optional<srf_engine::Json> read(const std::string& text, const Reply& reply);
  static void refuse(const srf_engine::Json& id, const std::string& why, const Reply& reply);
  // 두 부르기가 같은 것인가: 무엇을 · 어느 App 에게 · 무슨 값으로
  static std::string what(const srf_engine::Json& request);
  // 줄에 세운다. 실행은 워커 스레드에서 한다. still: 차례가 왔을 때 false 면 (InOrder 만) 하지 않고 거절한다. feedback: 액션의 진행을 보내는 길 (없으면 reply)
  void handle(const srf_engine::Json& request, Reply reply, Send send = {}, Still still = {}, Reply feedback = {});
  void handle(const std::string& text, Reply reply, Send send = {});

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

// Core RPCs: parameter services, controller switch, RL reload (markers/* and scheduler/call come with the srf-map and
// srf-scheduler web plugins).
// Navigation (nav/*) and map (map/*) RPCs come from srf-nav's web plugins, system/* from srf-system-agent's.
void register_default_web_rpc(WebRpc& rpc, srf_engine::Context& context);

}  // namespace srf_viz::web
