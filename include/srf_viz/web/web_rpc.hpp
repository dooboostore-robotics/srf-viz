#pragma once

// 브라우저 <-> 게이트웨이 JSON RPC. 저빈도 명령(지도/파라미터/액션)만 담당한다.
// 실제 처리는 로컬/원격 srf 서비스 호출로 이어진다 (PeerNetwork RPC).

#include <functional>
#include <memory>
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
  // 같은 브라우저 클라이언트로 보내는 응답/이벤트.
  using Reply = std::function<void(std::string)>;
  using Notify = std::function<void(const std::string& event, const srf_engine::Json& params)>;
  using Handler = std::function<srf_engine::Json(const srf_engine::Json& params, const Notify& notify)>;
  // 메시지 하나 (수십 MB 일 수 있다) 를 부른 브라우저에게만: 돌려주는 것은 { 어느 토픽의 것인지, 종류, 본문 }. slow 다
  struct Message {
    std::string topic;
    srf_engine::net::Kind kind{};
    std::vector<std::uint8_t> payload;
  };
  using MessageHandler = std::function<Message(const srf_engine::Json& params)>;
  // 그 답을 보내는 길: 토픽 ("토픽\0이름#id") · 프레임 [u8 kFrameRpcResponse][토픽][u8 종류][u32 rpc 번호][본문]
  using Send = std::function<void(const std::string& topic, std::vector<std::uint8_t> body)>;

  explicit WebRpc(srf_engine::Context& context);
  ~WebRpc();

  WebRpc(const WebRpc&) = delete;
  WebRpc& operator=(const WebRpc&) = delete;

  void add(std::string method, Handler handler, bool slow = false);  // slow: 오래 걸린다 (지도 복사 …) — 다른 rpc 가 기다리지 않게 따로 도는 스레드에서
  void add_message(std::string method, MessageHandler handler);  // 브라우저에서는 rpc() 의 답이 그 메시지다 (app.js)
  void start();
  void shutdown();

  // HttpServer 텍스트 프레임에서 호출한다. 파싱/실행은 워커 스레드에서 한다.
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
