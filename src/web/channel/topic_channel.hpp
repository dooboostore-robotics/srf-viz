#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "srf_engine/util/json.hpp"
#include "web/channel/web_channel.hpp"
#include "web/channel/web_socket_session.hpp"

namespace srf_engine::net {
struct Frame;
}

namespace srf_viz::web {

// 브라우저들과 토픽을 주고받는 길: 누가 무엇을 듣는지, 늦게 붙은 화면에 줄 마지막 것, 보내는 주기.
class TopicChannel final : public WebChannel {
 public:
  using SendHandler = std::function<void(const srf_engine::net::Frame&)>;

  explicit TopicChannel(SendHandler send_frame);
  ~TopicChannel() override;
  TopicChannel(const TopicChannel&) = delete;
  TopicChannel& operator=(const TopicChannel&) = delete;

  [[nodiscard]] std::string path() const override { return "/ws/topic"; }
  [[nodiscard]] WebPage::Line line() const override { return WebPage::Line::Topic; }
  void run(const std::shared_ptr<WebSocketSession>& session, WebPage& page) override;

  void broadcast_binary(std::vector<std::uint8_t> body);
  void broadcast_text(const std::string& text, bool keep = true);  // keep: WebSocketSession::send_text
  // 로봇 연결이 끊기면 늦게 붙는 브라우저에 옛 프레임을 보내지 않도록 캐시를 비운다.
  void clear_cache();
  // 래치(TransientLocal) 토픽: 마지막 프레임을 보관했다가 늦게 붙은 브라우저에 준다 (지도·지도 마커 …).
  void set_latched(const std::string& topic, bool latched);
  // latched 가운데 큰 것 (불러온 지도의 면 · 스플랫, 수십 MB): 그 토픽을 듣는다고 알린 브라우저에게만 준다 ({"type":"listen","topics":[…]}).
  //   이미 받은 그대로면 다시 주지 않고, 듣지 않는 사이 바뀌면 바뀌었다고만 알린다 ({"type":"changed"})
  void set_on_demand(const std::string& topic);
  void forget(const std::string& topic);  // 구독을 끊었다: 들고 있던 마지막 것을 놓는다
  // KEEP_ALL 토픽 (여러 장으로 나뉘어 오는 메시): 브라우저가 느려 큐가 차도 다른 토픽부터 버린다.
  void set_keep_all(const std::string& topic, bool keep_all);
  // 새 화면이 붙을 때 보낼 현재 상태(예: 로봇 연결 여부). HttpServer::start() 전에 부른다
  void set_text_on_connect(std::function<std::string()> handler) { text_on_connect_ = std::move(handler); }
  // 브라우저들이 고른 App (이름) 을 합친 것이 바뀔 때마다 ({"type":"apps","names":[…]}). 알린 브라우저가 하나도 없는 동안은 그대로 둔다. HttpServer::start() 전에 부른다
  void set_picked_handler(std::function<void(const std::vector<std::string>&)> handler) { picked_handler_ = std::move(handler); }

 private:
  using Frame = std::shared_ptr<const std::vector<std::uint8_t>>;
  struct Subscriber;  // 붙어 있는 화면 하나
  // 화면이 붙었다: 들고 있는 마지막 것과 지금 상태를 준다
  std::shared_ptr<Subscriber> join(std::shared_ptr<WebSocketSession> session);
  void leave(const std::shared_ptr<Subscriber>& subscriber);
  // 화면이 로봇에게 낸 것
  void pass_on(WebSocketSession::Bytes body, WebPage& page) const;
  // 화면이 이 서버에 알린 것 (글)
  void hear(Subscriber& subscriber, const std::string& text);
  void listen(Subscriber& subscriber, const srf_engine::Json& message);
  void pick(Subscriber& subscriber, const srf_engine::Json& names);
  void tell_picked();

  const SendHandler send_frame_;
  std::function<std::string()> text_on_connect_;
  std::function<void(const std::vector<std::string>&)> picked_handler_;
  std::mutex picked_mutex_;  // 바뀐 차례대로 알린다. subscribers_mutex_ 보다 먼저
  std::mutex subscribers_mutex_;
  std::vector<std::shared_ptr<Subscriber>> subscribers_;
  // 늦게 붙은 브라우저에도 지도/상태/모델 목록을 주기 위해 최신 프레임을 토픽별로 보관한다.
  // 고주기 토픽(tf/scan/odom)은 다음 메시지가 금방 오므로 캐시하지 않는다.
  // tf_static만 발행자별로 여러 프레임을 보관한다.
  std::mutex cache_mutex_;  // subscribers_mutex_ 보다 먼저
  std::set<std::string> latched_topics_, keep_all_topics_, on_demand_topics_;  // cache_mutex_로 보호
  std::map<std::string, std::vector<Frame>> cache_;
  // 브라우저 전송 주기 제한: 렌더(60fps)보다 자주 보내봐야 큐만 쌓인다.
  std::mutex throttle_mutex_;
  std::map<std::string, std::chrono::steady_clock::time_point> last_forward_;
};

}  // namespace srf_viz::web
