#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "srf_viz/web/web_auth.hpp"

namespace srf_engine::net {
struct Frame;
}

namespace srf_viz::web {

class Connection;
class Socket;
class TlsContext;
class TopicChannel;
class WebSocketSession;

// HTTP 정적 파일과 로그인, 그리고 /ws WebSocket 을 받아 토픽은 TopicChannel 에, 부르기는 text_handler 에 넘긴다.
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

  // 브라우저들과 토픽을 주고받는 길
  [[nodiscard]] TopicChannel& topics() { return *topics_; }

  void set_builtin_views(std::string json) { builtin_views_ = std::move(json); }
  // GET /package/<패키지>/<경로> → packages[<패키지>]/<경로> (URDF 의 package:// 메시 — 보통 context.packages()). start() 전에 부른다
  void set_packages(std::map<std::string, std::string> packages) { packages_ = std::move(packages); }

 private:
  enum class Stage { Waiting, Admitted, Dropped };  // 들어오기 전 (악수 · 요청 · PIN), 이 PC 이거나 로그인했다, 자리가 모자라 끊었다
  void accept_loop();
  void call(const std::weak_ptr<WebSocketSession>& session, const std::string& text);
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
  ManifestHandler manifest_;
  TextHandler text_handler_;
  const std::unique_ptr<TopicChannel> topics_;
  std::string builtin_views_ = R"(["map","3d"])";  // GET /builtin_views.json — 코어가 만들 뷰 (app.js 가 뷰를 만들기 전에 읽는다)
  std::atomic<bool> stopping_{false};
  int listen_fd_ = -1;
  std::thread accept_thread_;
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
};

}  // namespace srf_viz::web
