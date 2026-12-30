#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <set>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "srf_engine/util/json.hpp"
#include "srf_viz/web/web_auth.hpp"

namespace srf_engine::net {
struct Frame;
}

namespace srf_viz::web {

class Connection;
class Socket;
class TlsContext;

// HTTP 정적 파일 + /ws WebSocket. 브라우저와 로컬 토픽(ContextLink) 사이에서 프레임만 중계한다.
class HttpServer {
 public:
  using ManifestHandler = std::function<std::string()>;
  using SendHandler = std::function<void(const srf_engine::net::Frame&)>;
  using TextReply = std::function<void(std::string)>;
  using BinaryReply = std::function<void(const std::string& topic, std::vector<std::uint8_t> body)>;  // 같은 브라우저에게만. 크면 조각으로, 같은 토픽의 것과 차례대로
  using TextHandler = std::function<void(const std::string&, TextReply, BinaryReply)>;

  HttpServer(std::string bind_address, std::uint16_t port, std::vector<std::string> www_roots,
             SendHandler send_frame, ManifestHandler manifest = {}, TextHandler text_handler = {});
  ~HttpServer();

  HttpServer(const HttpServer&) = delete;
  HttpServer& operator=(const HttpServer&) = delete;

  // HTTPS 로만 연다 (평문으로 온 GET 은 https 로 돌려보낸다). start() 전에 부른다. 안 부르면 HTTP
  void set_tls(std::shared_ptr<const TlsContext> tls) { tls_ = std::move(tls); }
  void start();
  [[nodiscard]] std::uint16_t port() const { return bound_port_; }
  // 다른 기기가 넣을 숫자. 켠 터미널에만 보인다 — 로그 · 토픽 · 응답에 싣지 않는다
  [[nodiscard]] const std::string& pin() const { return login_.pin(); }

  void broadcast_binary(std::vector<std::uint8_t> body);
  void broadcast_text(const std::string& text);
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
  // 새 WebSocket 클라이언트가 붙을 때 보낼 현재 상태(예: 로봇 연결 여부).
  void set_text_on_connect(std::function<std::string()> handler) {
    text_on_connect_ = std::move(handler);
  }

  // 브라우저들이 고른 App (이름) 을 합친 것이 바뀔 때마다 ({"type":"apps","names":[…]}). 알린 브라우저가 하나도 없는 동안은 그대로 둔다. start() 전에 부른다
  void set_picked_handler(std::function<void(const std::vector<std::string>&)> handler) { picked_handler_ = std::move(handler); }

  void set_builtin_views(std::string json) { builtin_views_ = std::move(json); }
  // GET /package/<패키지>/<경로> → packages[<패키지>]/<경로> (URDF 의 package:// 메시 — 보통 context.packages()). start() 전에 부른다
  void set_packages(std::map<std::string, std::string> packages) { packages_ = std::move(packages); }

 private:
  struct Client;
  enum class Stage { Waiting, Admitted, Dropped };  // 들어오기 전 (악수 · 요청 · PIN), 이 PC 이거나 로그인했다, 자리가 모자라 끊었다
  void accept_loop();
  void listen(Client& client, const srf_engine::Json& message);
  void tell_picked();
  void handle_client(std::shared_ptr<Socket> socket, const std::string& peer, std::atomic<Stage>& stage);
  void drop_the_oldest_waiting();
  bool admit(Connection& connection, const std::string& peer, const std::string& method, const std::string& target, const HttpHeaders& headers);
  [[nodiscard]] std::optional<std::string> read_served(const std::filesystem::path& path) const;
  bool serve_static(Connection& connection, const std::string& target);
  void serve_package(Connection& connection, const std::string& target);

  PinLogin login_;
  std::shared_ptr<const TlsContext> tls_;
  std::string bind_address_;
  std::uint16_t port_ = 8080;
  std::uint16_t bound_port_ = 0;
  std::vector<std::string> www_roots_;
  std::map<std::string, std::string> packages_;
  SendHandler send_frame_;
  ManifestHandler manifest_;
  TextHandler text_handler_;
  std::string builtin_views_ = R"(["map","3d"])";  // GET /builtin_views.json — 코어가 만들 뷰 (app.js 가 뷰를 만들기 전에 읽는다)
  std::function<std::string()> text_on_connect_;
  std::function<void(const std::vector<std::string>&)> picked_handler_;
  std::mutex picked_mutex_;  // 바뀐 차례대로 알린다. clients_mutex_ 보다 먼저
  std::atomic<bool> stopping_{false};
  int listen_fd_ = -1;
  std::thread accept_thread_;
  std::mutex clients_mutex_;
  std::vector<std::shared_ptr<Client>> clients_;
  std::mutex threads_mutex_;
  // 요청마다 스레드 하나. 끝난 스레드는 다음 accept 때 join 해서 거둔다 (안 거두면 스택이 남아 요청마다 ~8 MB 가상 메모리가 샌다).
  struct Worker {
    struct Progress {
      std::atomic<bool> done{false};
      std::atomic<Stage> stage{Stage::Waiting};
    };
    std::thread thread;
    std::shared_ptr<Progress> progress;
    std::string peer;
    std::weak_ptr<Socket> socket;  // 끌 때 깨운다. 닫는 것은 스레드의 몫
  };
  std::vector<Worker> threads_;
  // 늦게 붙은 브라우저에도 지도/상태/모델 목록을 주기 위해 최신 프레임을 토픽별로 보관한다.
  // 고주기 토픽(tf/scan/odom)은 다음 메시지가 금방 오므로 캐시하지 않는다.
  // tf_static만 발행자별로 여러 프레임을 보관한다.
  std::mutex cache_mutex_;
  std::set<std::string> latched_topics_, keep_all_topics_, on_demand_topics_;  // cache_mutex_로 보호
  std::map<std::string, std::vector<std::shared_ptr<const std::vector<std::uint8_t>>>> cache_;
  // 브라우저 전송 주기 제한: 렌더(60fps)보다 자주 보내봐야 큐만 쌓인다.
  std::mutex throttle_mutex_;
  std::map<std::string, std::chrono::steady_clock::time_point> last_forward_;
};

}  // namespace srf_viz::web
