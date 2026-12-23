#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "srf_engine/context.hpp"
#include "srf_engine/net/origin.hpp"
#include "srf_engine/net/topic_codec.hpp"
#include "srf_engine/qos.hpp"

namespace srf_viz::web {

// 브라우저 프레임 프로토콜과 로컬 Context 토픽을 잇는 웹 Viz 전용 브리지.
// 어떤 토픽을 브라우저로 보낼지는 subscribe()로 VizWeb/플러그인이 정한다.
// 코어(engine)는 이 클래스를 모른다.
class ContextLink {
 public:
  struct TopicSpec {
    std::string name;
    srf_engine::net::Kind kind = srf_engine::net::Kind::String;
    srf_engine::QoS qos = srf_engine::QOS_DEFAULT;
  };

  using FrameHandler = std::function<void(const srf_engine::net::Frame&)>;
  using StatusHandler = std::function<void(bool)>;
  using IncomingHandler = std::function<void(const std::vector<srf_engine::net::IncomingMessage>&)>;

  explicit ContextLink(srf_engine::Context& context);
  ~ContextLink();

  ContextLink(const ContextLink&) = delete;
  ContextLink& operator=(const ContextLink&) = delete;

  void set_frame_handler(FrameHandler handler);
  void set_status_handler(StatusHandler handler);
  // 로봇에서 조각으로 받고 있는 큰 메시지: 있는 동안 0.25 초마다, 다 받으면 빈 것으로 한 번. start() 전에 부른다
  void set_incoming_handler(IncomingHandler handler);
  void start();
  // 같은 이름이 이미 구독 중이면 false. 성공하면 true.
  bool subscribe(const TopicSpec& topic);
  bool unsubscribe(const std::string& name);
  // App 단위 구독: 그 App (이름) 이 낸 그 토픽을 브라우저로 넘기지 않는다 (muted) · 다시 넘긴다. 토픽 구독 (네트워크) 은 그대로 —
  //   다른 App 의 같은 토픽은 계속 온다. 이름으로 기억해 로봇을 다시 켜도 (id 가 바뀌어도) 그대로다
  void set_app_muted(const std::string& topic, const std::string& app, bool muted);
  [[nodiscard]] std::vector<std::string> muted_apps(const std::string& topic) const;
  [[nodiscard]] bool subscribed(const std::string& name) const;
  void shutdown();

  [[nodiscard]] bool connected() const;
  [[nodiscard]] std::string endpoint() const;
  [[nodiscard]] bool send(const srf_engine::net::Frame& frame);

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace srf_viz::web
