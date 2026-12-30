#include "srf_engine/util/strings.hpp"
#include "srf_viz/web/http_server.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>

#include "srf_engine/net/app_filter.hpp"
#include "srf_engine/net/net_protocol.hpp"
#include "srf_engine/util/i18n/language.hpp"
#include "srf_engine/util/i18n/error.hpp"
#include "srf_engine/util/i18n/table.hpp"
#include "srf_viz/web/websocket.hpp"
#include "srf_viz/core/i18n.hpp"
#include "web/connection/plain_connection.hpp"
#include "web/tls/tls_context.hpp"

namespace srf_viz::web {

namespace {

constexpr std::size_t kMaxRequest = 16u * 1024u;
constexpr std::size_t kMaxQueue = 256;
constexpr std::size_t kMostWaiting = 64;  // 아직 들어오지 않은 (악수 · 요청 · PIN 전) 연결
constexpr std::chrono::seconds kRequestLimit{5};  // 첫 바이트 · 악수 · 요청을 모두 합쳐
constexpr std::size_t kMaxPicked = 64;  // 한 화면이 고르는 App

// 브라우저가 보낸 글이 App 이름인가: "이름#id" · "/regex/" 는 고르는 글이라 로봇에게 다르게 읽힌다
bool is_app_name(const std::string& text) {
  if (text.empty() || text.size() > 255) return false;
  try {
    srf_engine::net::check_app_name(text);
    return true;
  } catch (const std::invalid_argument&) {
    return false;
  }
}

std::optional<std::string> frame_topic(const std::vector<std::uint8_t>& body) {
  return srf_engine::net::frame_topic(body);
}

// 표시용 고주기 토픽: 브라우저 큐에 같은 토픽이 이미 있으면 최신 프레임으로 교체한다.
// (이벤트/명령 토픽은 절대 합치지 않는다.)
// 프레임의 토픽은 "토픽" 또는 "토픽\0이름#id" (낸 앱 — context_link.cpp). 아래 규칙은 앞 토픽 이름으로 판단하고,
// 캐시 · 합치기 · 속도 제한의 키는 전체 이름이라 앱마다 따로 센다.
std::string base_topic(const std::string& wire) { return wire.substr(0, wire.find('\0')); }

bool latest_only(const std::string& wire) {
  const std::string topic = base_topic(wire);
  // tf · tf_static 은 노드마다 별도 프레임으로 오므로 합치거나 솎으면 안 된다
  // (관절 · map→odom · URDF 고정 관절이 서로 다른 메시지다). tf 는 로봇 하나에 100 KB/s 가 안 된다.
  return topic == "joint_states" || topic == "odom" ||
         topic == "odometry/filtered" || topic == "scan" || topic == "imu" ||
         topic == "diagnostics_agg" || topic == "diagnostics_toplevel_state" || topic == "local_plan" || topic == "moveit_state" ||
         topic == "moveit_status" || topic == "arm_status" || topic == "slam_status" ||
         topic == "goal_status" || topic == "collision_status" || topic == "rl_nav_status" ||
         topic == "camera/color/image_raw" || topic == "camera/depth/image_rect_raw";
}

// 브라우저로 내보내는 최대 주기(ms). 0 = 제한 없음. 렌더가 60fps면 그 이상은 의미가 없다.
int throttle_period_ms(const std::string& wire) {
  const std::string topic = base_topic(wire);
  if (topic == "joint_states") return 33;                          // 30Hz
  if (topic == "odom" || topic == "odometry/filtered") return 50;  // 20Hz
  if (topic == "local_plan") return 100;                           // 10Hz
  return 0;
}

// 큐가 밀려도 절대 먼저 버리면 안 되는 프레임(지도/모델/이벤트). 고주기 표시 토픽을 먼저 버린다.
bool keep_frame(const std::string& wire) {
  const std::string topic = base_topic(wire);
  return topic == "map" || topic == "global_costmap/costmap" ||
         topic == "local_costmap/costmap" || topic == "robot_description" ||
         topic == "tf_static" || topic == "map_list" || topic == "moveit_path" ||
         topic == "moveit_arm";
}

bool cacheable(const std::string& wire) {
  const std::string topic = base_topic(wire);
  return topic == "map" || topic == "global_costmap/costmap" || topic == "local_costmap/costmap" ||
         topic == "map_list" || topic == "map_status" || topic == "map_name" || topic == "map_markers" ||
         topic == "slam_status" ||
         topic == "goal_status" || topic == "collision_status" || topic == "robot_description" ||
         topic == "rl_nav_model_list" || topic == "rl_nav_status" || topic == "moveit_status" ||
         topic == "moveit_state" || topic == "moveit_target_pose" || topic == "moveit_arm" ||
         topic == "moveit_path" || topic == "arm_status" || topic == "tf_static";
}

std::string content_type(const std::string& path) {
  const auto dot = path.rfind('.');
  const std::string extension = dot == std::string::npos ? "" : path.substr(dot);
  if (extension == ".html" || extension == ".htm") {
    return "text/html; charset=utf-8";
  }
  if (extension == ".js" || extension == ".mjs") {
    return "text/javascript; charset=utf-8";
  }
  if (extension == ".css") {
    return "text/css; charset=utf-8";
  }
  if (extension == ".json") {
    return "application/json; charset=utf-8";
  }
  if (extension == ".svg") {
    return "image/svg+xml";
  }
  if (extension == ".png") {
    return "image/png";
  }
  if (extension == ".ico") {
    return "image/x-icon";
  }
  return "application/octet-stream";
}

// 바깥에서 온 글 (App 이름 · 토픽 이름 · 녹화 이름) 이 어쩌다 HTML 로 들어가도 프로그램이 되지 않게: 이 서버의 파일만 돌린다. blob: 은 splats3d.js 의 Worker
constexpr char kScriptPolicy[] = "Content-Security-Policy: script-src 'self'; worker-src 'self' blob:; object-src 'none'; base-uri 'none'\r\n";

// extra: 더 넣을 헤더 줄 ("이름: 값\r\n")
bool send_response(Connection& connection, int status, const std::string& reason, const std::string& body,
                   const std::string& type, const std::string& extra = {}) {
  std::ostringstream header;
  header << "HTTP/1.1 " << status << ' ' << reason << "\r\n";
  header << "Content-Type: " << type << "\r\n";
  header << "Content-Length: " << body.size() << "\r\n";
  header << "Cache-Control: no-store, max-age=0\r\n";
  header << "X-Frame-Options: SAMEORIGIN\r\n";  // 이 PC 는 PIN 없이 열리니, 남의 페이지가 화면을 안에 숨겨 누르게 하지 못하게
  header << extra << "Connection: close\r\n\r\n";
  const std::string text = header.str();
  return connection.send(reinterpret_cast<const std::uint8_t*>(text.data()), text.size()) &&
         (body.empty() || connection.send(reinterpret_cast<const std::uint8_t*>(body.data()), body.size()));
}

// 고리로 이어진 길까지 풀어서 folder 안인가. 풀지 못하면 안이라고 본다
bool is_inside(const std::filesystem::path& path, const std::filesystem::path& folder) {
  std::error_code error;
  const auto real = std::filesystem::weakly_canonical(path, error);
  const auto rest = real.lexically_relative(folder);
  return error || (!rest.empty() && *rest.begin() != "..");
}

bool read_request(Connection& connection, std::string& request, Socket::Time deadline) {
  std::uint8_t buffer[4096];
  connection.receive_until(deadline);
  while (request.size() < kMaxRequest && std::chrono::steady_clock::now() < deadline) {
    const std::size_t received = connection.receive(buffer, sizeof(buffer));
    if (received == 0) {
      return false;
    }
    request.append(reinterpret_cast<const char*>(buffer), received);
    if (request.find("\r\n\r\n") != std::string::npos) {
      return true;
    }
  }
  return false;
}

}  // namespace

struct HttpServer::Client {
  Client(std::shared_ptr<Connection> browser, bool joins_parts) : connection(std::move(browser)), parts(joins_parts) {
    writer = std::thread([this] { writer_loop(); });
  }

  ~Client() { stop(); }

  struct Item {
    std::uint8_t opcode = 0x2;
    std::string topic;
    std::shared_ptr<const std::vector<std::uint8_t>> frame;
    bool keep = false;  // 큐가 밀려도 먼저 버리지 않는다
  };

  // newest: 같은 토픽 · 같은 App 의 기다리던 (보내던) 옛 것을 이것이 대신한다 (latched)
  void enqueue(std::uint8_t frame_opcode, std::shared_ptr<const std::vector<std::uint8_t>> frame,
               std::string topic = {}, bool keep_all = false, bool newest = false) {
    const bool keep = keep_all || newest || frame_opcode != 0x2 || keep_frame(topic);  // 글 (rpc 의 답) 도 버리지 않는다
    {
      std::lock_guard<std::mutex> lock(queue_mutex);
      if (!alive.load()) {
        return;
      }
      const auto same = [&](const Item& item) { return item.opcode == 0x2 && item.topic == topic; };
      // 고주기 표시 토픽은 큐에 이미 있으면 자리에서 최신 값으로 교체한다 (지연 누적 방지).
      if (frame_opcode == 0x2 && latest_only(topic)) {
        for (auto it = queue.rbegin(); it != queue.rend(); ++it) {
          if (same(*it)) {
            it->frame = std::move(frame);
            queue_cv.notify_one();
            return;
          }
        }
      }
      if (newest) {
        std::erase_if(queue, same);
        std::erase_if(bulk, same);
        if (sending.frame && same(sending) && replaced.insert(topic).second) sending = {};  // 두 번 이어서는 아니다: 느린 브라우저에서 자주 바뀌는 지도가 영영 안 가지 않게
      }
      // 큰 것은 뒷줄에서 조각으로: 앞줄 (작은 것) 이 비는 사이마다 하나씩. 같은 토픽은 차례를 지키려고 그 뒤에 선다
      const bool behind = (sending.frame && same(sending)) || std::any_of(bulk.begin(), bulk.end(), same);
      const bool big = parts && frame_opcode == 0x2 && (behind || frame->size() > kWebPartAbove);
      (big ? bulk : queue).push_back(Item{frame_opcode, std::move(topic), std::move(frame), keep});
      while (queue.size() + bulk.size() > kMaxQueue) {
        const auto droppable = [](const Item& item) { return !item.keep; };
        if (const auto victim = std::find_if(bulk.begin(), bulk.end(), droppable); victim != bulk.end()) {
          bulk.erase(victim);
          continue;
        }
        auto victim = std::find_if(queue.begin(), queue.end(), droppable);
        if (victim == queue.end()) {
          if (queue.empty()) break;
          victim = queue.begin();
        }
        queue.erase(victim);
      }
    }
    queue_cv.notify_one();
  }

  // 그 토픽의 기다리던 · 보내던 것을 버린다. 있었으면 true
  bool drop(const std::string& topic) {
    std::lock_guard<std::mutex> lock(queue_mutex);
    const auto same = [&](const Item& item) { return item.opcode == 0x2 && item.topic == topic; };
    const bool was_sending = sending.frame && same(sending);
    if (was_sending) sending = {};
    return std::erase_if(queue, same) + std::erase_if(bulk, same) > 0 || was_sending;
  }

  void stop() {
    // 이미 다른 경로에서 alive=false가 됐어도 writer는 반드시 join한다.
    // (join하지 않은 std::thread가 소멸하면 std::terminate)
    {
      // 잠금 안에서 내린다: writer 가 queue_mutex 를 쥐고 술어 (alive · 큐) 를 본 뒤 잠들기 전에
      // 내리고 알리면 그 알림을 놓치고 영원히 기다린다 (그러면 아래 join 이 끝나지 않는다).
      std::lock_guard<std::mutex> lock(queue_mutex);
      alive.store(false);
    }
    queue_cv.notify_all();
    connection->shutdown();
    if (writer.joinable() && writer.get_id() != std::this_thread::get_id()) {
      writer.join();
    }
  }

  void writer_loop() {
    while (alive.load()) {
      std::vector<Item> batch;
      Item part;
      std::size_t offset = 0;
      std::uint32_t number = 0;
      {
        std::unique_lock<std::mutex> lock(queue_mutex);
        const auto idle = [this] { return queue.empty() && bulk.empty() && !sending.frame; };
        queue_cv.wait(lock, [&] { return !alive.load() || !idle(); });
        if (!alive.load() && idle()) {
          return;
        }
        while (!queue.empty() && batch.size() < 32) {
          batch.push_back(std::move(queue.front()));
          queue.pop_front();
        }
        if (!sending.frame && !bulk.empty()) {
          sending = std::move(bulk.front());
          bulk.pop_front();
          sent = 0, ++part_number;
        }
        if (sending.frame) {
          part = sending, offset = sent, number = part_number;
          sent += kWebPartSize;
          if (sent >= sending.frame->size()) {
            replaced.erase(sending.topic);
            sending = {};
          }
        }
      }
      bool ok = true;
      for (const auto& item : batch) ok = ok && websocket_send_frame(*connection, item.opcode, *item.frame);
      if (ok && part.frame) {
        const std::size_t total = part.frame->size(), size = std::min(kWebPartSize, total - offset);
        std::vector<std::uint8_t> body{kWebPart};
        body.reserve(13 + size);
        for (const std::size_t value : {std::size_t{number}, offset, total})
          for (int i = 0; i < 4; ++i) body.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
        body.insert(body.end(), part.frame->begin() + static_cast<std::ptrdiff_t>(offset), part.frame->begin() + static_cast<std::ptrdiff_t>(offset + size));
        ok = websocket_send_frame(*connection, 0x2, body);
      }
      if (!ok) {
        alive.store(false);
        connection->shutdown();
        return;
      }
    }
  }

  const std::shared_ptr<Connection> connection;
  std::atomic<bool> alive{true};
  std::mutex queue_mutex;
  std::condition_variable queue_cv;
  std::deque<Item> queue, bulk;  // bulk: 큰 것 (조각으로)
  Item sending;                  // 조각으로 보내는 중인 것
  std::size_t sent = 0;
  std::uint32_t part_number = 0;
  std::set<std::string> replaced;
  const bool parts;  // 조각을 합칠 줄 아는 화면 (/ws?parts=1). 옛 app.js 를 띄워 둔 탭에는 전처럼 통째로 보낸다
  // 아래는 cache_mutex_: 고른 동안만 받는 토픽 (set_on_demand) 가운데 이 화면이 듣는 것 · 이 화면이 마지막으로 받은 것 (낸 App 마다)
  std::set<std::string> listens;
  std::set<std::string> picked;  // clients_mutex_ · 이 화면이 고른 App (이름). 비면 아직 알리지 않았다
  std::map<std::string, std::weak_ptr<const std::vector<std::uint8_t>>> given;
  std::thread writer;
};

HttpServer::HttpServer(std::string bind_address, std::uint16_t port,
                       std::vector<std::string> www_roots, SendHandler send_frame,
                       ManifestHandler manifest, TextHandler text_handler)
    : bind_address_(std::move(bind_address)),
      port_(port),
      www_roots_(std::move(www_roots)),
      send_frame_(std::move(send_frame)),
      manifest_(std::move(manifest)),
      text_handler_(std::move(text_handler)) {}

HttpServer::~HttpServer() {
  if (stopping_.exchange(true)) {
    return;
  }
  if (listen_fd_ >= 0) {
    ::shutdown(listen_fd_, SHUT_RDWR);  // 리눅스에서는 바로 깨운다 (맥은 accept_loop 의 poll 이 본다). 닫기는 accept 스레드가 끝난 뒤: 읽는 중에 닫고 -1 을 쓰면 경쟁이고, 그 번호가 다시 쓰일 수 있다
  }
  if (accept_thread_.joinable()) {
    accept_thread_.join();
  }
  if (listen_fd_ >= 0) {
    ::close(listen_fd_);
    listen_fd_ = -1;
  }
  {
    std::lock_guard<std::mutex> lock(threads_mutex_);
    for (auto& worker : threads_) {  // 악수 · 요청을 기다리던 것, 붙어 있는 화면, 받지 않는 손님에게 보내던 것까지 모두 깨운다
      if (const auto socket = worker.socket.lock()) socket->shutdown();
    }
    for (auto& worker : threads_) {
      if (worker.thread.joinable()) {
        worker.thread.join();
      }
    }
    threads_.clear();
  }
  std::lock_guard<std::mutex> lock(clients_mutex_);
  clients_.clear();
}

void HttpServer::start() {
  if (tls_) {  // 열쇠가 든 폴더를 웹으로 내주게 되어 있으면 켜지 않는다
    auto served = www_roots_;
    for (const auto& [name, folder] : packages_) served.push_back(folder);
    for (const auto& folder : served) {
      if (is_inside(tls_->key_folder(), std::filesystem::weakly_canonical(folder.empty() ? "." : folder))) throw i18n::Error("srf-viz.tls.folder_is_served", tls_->key_folder().string(), folder);
    }
  }
  const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) {
    throw i18n::Error("srf-viz.http_server.web_cannot_create_a_socket");
  }
  int enabled = 1;
  (void)::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &enabled, sizeof(enabled));
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_port = htons(port_);
  if (::inet_pton(AF_INET, bind_address_.c_str(), &address.sin_addr) != 1) {
    ::close(fd);
    throw i18n::Error("srf-viz.http_server.web_bind_takes_an_ipv4", bind_address_.c_str());
  }
  if (::bind(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0) {
    ::close(fd);
    throw i18n::Error("srf-viz.http_server.web_cannot_use_this_address", bind_address_.c_str(), static_cast<int>(port_));
  }
  if (::listen(fd, SOMAXCONN) != 0) {
    ::close(fd);
    throw i18n::Error("srf-viz.http_server.web_cannot_listen");
  }
  sockaddr_in bound{};
  socklen_t length = sizeof(bound);
  if (::getsockname(fd, reinterpret_cast<sockaddr*>(&bound), &length) == 0) {
    bound_port_ = ntohs(bound.sin_port);
  } else {
    bound_port_ = port_;
  }
  listen_fd_ = fd;
  accept_thread_ = std::thread([this] { accept_loop(); });
}

void HttpServer::accept_loop() {
  while (!stopping_.load()) {
    pollfd waiting{listen_fd_, POLLIN, 0};
    if (::poll(&waiting, 1, 200) <= 0) continue;  // 맥에서는 shutdown 이 accept 를 안 깨운다: 멈추라는지 스스로 본다
    sockaddr_in peer{};
    socklen_t length = sizeof(peer);
    const int fd = ::accept(listen_fd_, reinterpret_cast<sockaddr*>(&peer), &length);
    if (fd < 0) {
      if (errno == EINTR || errno == ECONNABORTED) {
        continue;
      }
      if (stopping_.load() || errno == EBADF || errno == EINVAL) {
        break;  // 닫힌 소켓
      }
      // fd 가 모자라다 (EMFILE) 등 지나가는 오류: 여기서 끝내면 서버가 다시는 접속을 받지 못한다
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
      continue;
    }
    auto socket = std::make_shared<Socket>(fd);
    std::lock_guard<std::mutex> lock(threads_mutex_);
    threads_.erase(std::remove_if(threads_.begin(), threads_.end(),
                                  [](Worker& worker) {
                                    if (!worker.progress->done.load()) return false;
                                    worker.thread.join();
                                    return true;
                                  }),
                   threads_.end());
    drop_the_oldest_waiting();
    char address[INET_ADDRSTRLEN] = {};
    (void)::inet_ntop(AF_INET, &peer.sin_addr, address, sizeof(address));
    const auto progress = std::make_shared<Worker::Progress>();
    const std::weak_ptr<Socket> watched = socket;
    try {
      threads_.push_back(Worker{std::thread([this, socket = std::move(socket), progress, from = std::string(address)]() mutable {
                                  handle_client(std::move(socket), from, progress->stage);
                                  progress->done.store(true);
                                }),
                                progress, address, watched});
    } catch (const std::system_error&) {  // 스레드를 못 만들었다: 이 손님의 소켓만 닫히고 (람다와 함께) 서버는 계속한다
    }
  }
}

// 들어오지 않은 연결이 꽉 찼으면 하나를 끊는다 (새로 온 것은 막지 않는다): 가장 많이 기다리는 주소의 가장 오래된 것. 한 기기가 쏟아내도 다른 기기는 E-STOP 을 누르러 들어온다
// 이 PC 의 것은 다른 주소의 것이 없을 때만. threads_mutex_ 를 쥐고 부른다
void HttpServer::drop_the_oldest_waiting() {
  const auto waits = [](const Worker& worker) { return worker.progress->stage.load() == Stage::Waiting && !worker.progress->done.load(); };
  std::map<std::string, std::size_t> of_peer;
  std::size_t all = 0;
  for (const auto& worker : threads_) {
    if (waits(worker)) ++of_peer[worker.peer], ++all;
  }
  if (all < kMostWaiting) return;
  const auto rank = [&](const Worker& worker) -> std::size_t { return !waits(worker) ? 0 : worker.peer == "127.0.0.1" ? 1 : 1 + of_peer[worker.peer]; };
  auto oldest = threads_.begin();  // 붙은 차례대로 있다
  std::size_t most = 0;
  for (auto it = threads_.begin(); it != threads_.end(); ++it) {
    if (const auto its = rank(*it); its > most) oldest = it, most = its;
  }
  auto waiting = Stage::Waiting;
  if (!oldest->progress->stage.compare_exchange_strong(waiting, Stage::Dropped)) return;  // 그 사이 들어왔다
  if (const auto socket = oldest->socket.lock()) socket->shutdown();
}

// 모든 요청 (정적 · /package · WebSocket) 이 지나는 한 곳. false = 여기서 답하고 끝냈다.
bool HttpServer::admit(Connection& connection, const std::string& peer, const std::string& method, const std::string& target, const HttpHeaders& headers) {
  const auto header = [&](const char* name) {
    const auto found = headers.find(name);
    return found == headers.end() ? std::string{} : found->second;
  };
  if (!own_page_request(headers, tls_ != nullptr)) {
    send_response(connection, 403, "Forbidden", tr("srf-viz.http_server.not_at_this_address_open"), "text/plain; charset=utf-8");
    return false;
  }
  const std::string path = target.substr(0, target.find('?'));
  if (tls_ && !connection.secure()) {  // https 로 켰는데 http 로 왔다: PIN 도 화면도 평문으로는 오가지 않는다
    if (method == "GET") send_response(connection, 307, "Temporary Redirect", "https", "text/plain", "Location: https://" + header("host") + target + "\r\n");
    else send_response(connection, 403, "Forbidden", "https", "text/plain");
    return false;
  }
  if (tls_ && method == "GET" && path == "/certificate") {  // 휴대폰이 화면을 믿기 전에 설치하는 것: 발급자의 공개 인증서뿐
    send_response(connection, 200, "OK", tls_->authority(), "application/x-x509-ca-cert");
    return false;
  }
  // 쿠키는 포트를 가리지 않는다: 한 PC 의 viz 둘이 서로 덮지 않게. __Host-: 브라우저가 https 로 받은 것만 이 이름으로 둔다 (http 로 심지 못하고, http 로 켠 때의 것과 섞이지 않는다)
  const std::string cookie = (tls_ ? "__Host-srf_viz_" : "srf_viz_") + std::to_string(bound_port_) + "=";
  if (method == "POST" && target == "/login") {
    const auto result = login_.login(peer, header("x-srf-pin"));
    if (!result.session.empty()) {
      send_response(connection, 200, "OK", "", "text/plain", "Set-Cookie: " + cookie + result.session + "; HttpOnly; SameSite=Strict; Path=/" + (tls_ ? "; Secure" : "") + "\r\n");
      return false;
    }
    if (result.checked && result.wait_s > 0) {
      std::fputs(i18n::text("srf-viz.http_server.viz_web_several_wrong_pins", peer, result.wait_s).c_str(), stdout);
      std::fflush(stdout);
    }
    send_response(connection, result.checked ? 403 : 429, result.checked ? "Forbidden" : "Too Many Requests", "", "text/plain",
                  "Retry-After: " + std::to_string(result.wait_s) + "\r\n");
    return false;
  }
  if (from_this_pc(peer, headers)) return true;
  std::istringstream cookies(header("cookie"));
  for (std::string item; std::getline(cookies, item, ';');) {
    item = srf_engine::strings::trim(item);
    if (item.rfind(cookie, 0) == 0 && login_.has_session(item.substr(cookie.size()))) return true;
  }
  if (method != "GET" || (path != "/" && path != "/index.html") || !serve_static(connection, "/pin.html")) {
    send_response(connection, 401, "Unauthorized", "PIN", "text/plain");
  }
  return false;
}

void HttpServer::handle_client(std::shared_ptr<Socket> socket, const std::string& peer, std::atomic<Stage>& stage) {
  const auto deadline = std::chrono::steady_clock::now() + kRequestLimit;
  std::shared_ptr<Connection> connection;
  if (tls_) connection = tls_->accept(std::move(socket), deadline);
  else connection = std::make_shared<PlainConnection>(std::move(socket));
  std::string request;
  if (!connection || !read_request(*connection, request, deadline)) {
    return;
  }
  std::istringstream stream(request);
  std::string method;
  std::string target;
  std::string version;
  stream >> method >> target >> version;

  HttpHeaders headers;
  std::string line;
  std::getline(stream, line);  // 요청 줄의 남은 부분(\r)을 버린다.
  while (std::getline(stream, line)) {
    if (line == "\r" || line.empty()) {
      break;
    }
    const auto colon = line.find(':');
    if (colon == std::string::npos) {
      continue;
    }
    headers[srf_engine::strings::lower(srf_engine::strings::trim(line.substr(0, colon)))] = srf_engine::strings::trim(line.substr(colon + 1));
  }

  if (target.empty() || target.front() != '/') {  // "x/etc/passwd" 는 첫 글자를 떼면 절대 경로가 된다
    send_response(*connection, 400, "Bad Request", "bad path", "text/plain");
    return;
  }
  if (!admit(*connection, peer, method, target, headers)) {
    return;
  }
  if (auto waiting = Stage::Waiting; !stage.compare_exchange_strong(waiting, Stage::Admitted)) return;  // 그 사이 자리를 내주었다
  if (method != "GET") {
    send_response(*connection, 405, "Method Not Allowed", "method not allowed", "text/plain");
    return;
  }

  const bool websocket = headers.find("sec-websocket-key") != headers.end() &&
                         srf_engine::strings::lower(headers["upgrade"]).find("websocket") != std::string::npos;
  if (websocket) {
    const std::string key = headers["sec-websocket-key"];
    const std::string accept = websocket_accept(key);
    const std::string response = "HTTP/1.1 101 Switching Protocols\r\n"
                                 "Upgrade: websocket\r\n"
                                 "Connection: Upgrade\r\n"
                                 "Sec-WebSocket-Accept: " + accept + "\r\n\r\n";
    if (!connection->send(reinterpret_cast<const std::uint8_t*>(response.data()), response.size())) {
      return;
    }
    // 요청을 읽을 때 건 마감을 푼다: 그대로 두면 5 초 뒤에 브라우저를 끊고,
    //   브라우저는 끊길 때마다 받은 지도 등을 지워서 (clearRobotData) 캐시가 빈 때 지도가 안 나왔다
    connection->receive_until(Socket::kForever);
    auto client = std::make_shared<Client>(connection, target.find("parts=1") != std::string::npos);
    {
      std::lock_guard<std::mutex> lock(cache_mutex_);
      for (const auto& [topic_name, frames] : cache_) {
        if (client->parts && on_demand_topics_.count(base_topic(topic_name)) != 0) continue;  // 듣는다고 할 때
        for (const auto& frame : frames) {
          client->enqueue(0x2, frame, topic_name, true);
        }
      }
      std::lock_guard<std::mutex> clients_lock(clients_mutex_);  // 캐시를 준 뒤 목록에 들기 전에 온 것을 놓치지 않게 함께
      clients_.push_back(client);
    }
    if (text_on_connect_) {
      std::string text = text_on_connect_();
      if (!text.empty()) {
        client->enqueue(0x1, std::make_shared<const std::vector<std::uint8_t>>(
                                  text.begin(), text.end()));
      }
    }
    std::uint8_t split_opcode = 0;          // 나뉘어 오는 중인 메시지 (0 = 없다)
    std::vector<std::uint8_t> split;
    while (client->alive.load() && !stopping_.load()) {
      bool final = true;
      std::uint8_t opcode = 0;
      std::vector<std::uint8_t> payload;
      if (!websocket_read_frame(*connection, final, opcode, payload)) {
        break;
      }
      if (opcode < 0x8 && (!final || opcode == 0)) {
        if ((opcode == 0) != (split_opcode != 0) || split.size() + payload.size() > kWebMostIn) break;  // 차례가 틀렸거나 너무 크다
        if (opcode != 0) split_opcode = opcode;
        split.insert(split.end(), payload.begin(), payload.end());
        if (!final) continue;
        opcode = std::exchange(split_opcode, std::uint8_t{0}), payload = std::exchange(split, {});
      }
      if (opcode == 0x1) {
        const std::string text(payload.begin(), payload.end());
        if (text.starts_with(R"({"type":"listen")")) {
          if (const auto message = srf_engine::Json::parse(text)) listen(*client, *message);
          continue;
        }
        if (text.starts_with(R"({"type":"apps")")) {
          if (const auto message = srf_engine::Json::parse(text); message && (*message)["names"].is_array()) {
            {
              std::lock_guard<std::mutex> lock(clients_mutex_);
              client->picked.clear();
              for (const auto& name : (*message)["names"].as_array()) {
                if (client->picked.size() == kMaxPicked) break;
                if (is_app_name(name.as_string())) client->picked.insert(name.as_string());
              }
            }
            tell_picked();
          }
          continue;
        }
        if (text_handler_) {
          std::weak_ptr<Client> weak = client;
          text_handler_(text,
                        [weak](std::string reply) {
                          if (auto target = weak.lock()) {
                            auto frame = std::make_shared<const std::vector<std::uint8_t>>(
                                reply.begin(), reply.end());
                            target->enqueue(0x1, std::move(frame));
                          }
                        },
                        [weak](const std::string& topic, std::vector<std::uint8_t> body) {
                          if (auto target = weak.lock()) target->enqueue(0x2, std::make_shared<const std::vector<std::uint8_t>>(std::move(body)), topic, true);
                        });
        }
        continue;
      }
      if (opcode == 0x2) {
        if (const auto frame = srf_engine::net::decode_body(payload)) {
          if (send_frame_) {
            send_frame_(*frame);
          }
        }
      } else if (opcode == 0x8) {
        break;
      } else if (opcode == 0x9) {
        auto pong = std::make_shared<const std::vector<std::uint8_t>>(std::move(payload));
        client->enqueue(0xA, std::move(pong));
      }
    }
    client->stop();
    {
      std::lock_guard<std::mutex> lock(clients_mutex_);
      clients_.erase(std::remove(clients_.begin(), clients_.end(), client), clients_.end());
    }
    tell_picked();
    return;
  }

  std::string path = target;
  const auto query = path.find('?');
  if (query != std::string::npos) {
    path.resize(query);
  }
  if (path.empty() || path == "/") {
    path = "/index.html";
  }
  if (path.find("..") != std::string::npos || path.find("//") != std::string::npos) {  // "//etc/passwd" 는 root / "/etc/passwd" = 절대 경로가 된다
    send_response(*connection, 400, "Bad Request", "bad path", "text/plain");
    return;
  }
  if (path.rfind("/package/", 0) == 0) {
    serve_package(*connection, path);
  } else if (!serve_static(*connection, path)) {
    send_response(*connection, 404, "Not Found", "not found", "text/plain");
  }
}

// 내줄 파일의 내용. 열쇠가 든 폴더의 것은 어떤 길로 (링크, 켠 뒤에 바뀐 폴더) 닿아도 없는 것으로 친다
std::optional<std::string> HttpServer::read_served(const std::filesystem::path& path) const {
  if (tls_ && is_inside(path, tls_->key_folder())) return std::nullopt;
  std::ifstream file(path, std::ios::binary);
  if (!file) return std::nullopt;
  std::ostringstream buffer;
  buffer << file.rdbuf();
  return buffer.str();
}

bool HttpServer::serve_static(Connection& connection, const std::string& target) {
  if (target == "/builtin_views.json") {
    return send_response(connection, 200, "OK", builtin_views_, "application/json; charset=utf-8");
  }
  if (target == "/lang.json") {  // {언어: {키: 글}}
    std::string all;
    for (const auto& language : i18n::languages()) all += (all.empty() ? "{\"" : ",\"") + language + "\":" + i18n::table_json(language);
    return send_response(connection, 200, "OK", all + "}", "application/json; charset=utf-8");
  }
  if (target == "/plugins.json" && manifest_) {
    return send_response(connection, 200, "OK", manifest_(), "application/json; charset=utf-8");
  }
  for (const auto& root : www_roots_) {
    std::filesystem::path path = std::filesystem::path(root) / target.substr(1);
    const auto body = read_served(path);
    if (!body) {
      continue;
    }
    // pin.html 은 혼자 서는 파일이라 스크립트가 안에 있다. 바깥에서 온 글은 거기 없다
    return send_response(connection, 200, "OK", *body, content_type(path.string()), target == "/pin.html" ? "" : kScriptPolicy);
  }
  return false;
}

void HttpServer::serve_package(Connection& connection, const std::string& target) {
  const std::string rest = target.substr(std::string_view("/package/").size());
  const auto slash = rest.find('/');
  const auto package = slash == std::string::npos ? packages_.end() : packages_.find(rest.substr(0, slash));
  if (package == packages_.end() || slash + 1 == rest.size()) {
    send_response(connection, 404, "Not Found", "unknown package", "text/plain");
    return;
  }
  // 패키지 폴더 밖으로 못 나가게: 정리한 경로가 폴더 아래인지 본다 (.. · // 는 위에서 이미 막는다)
  const std::filesystem::path root = std::filesystem::path(package->second).lexically_normal();
  const std::filesystem::path path = (root / rest.substr(slash + 1)).lexically_normal();
  const std::string relative = path.lexically_relative(root).string();
  if (relative.empty() || relative == "." || relative.rfind("..", 0) == 0) {
    send_response(connection, 400, "Bad Request", "bad path", "text/plain");
    return;
  }
  const auto body = read_served(path);
  if (!body || std::filesystem::is_directory(path)) {
    send_response(connection, 404, "Not Found", "not found", "text/plain");
    return;
  }
  send_response(connection, 200, "OK", *body, content_type(path.string()), kScriptPolicy);
}

namespace {
// 화면이 들고 있는 그 토픽의 값은 옛 것이다
std::shared_ptr<const std::vector<std::uint8_t>> changed_message(const std::string& wire) {
  const std::string topic = base_topic(wire);
  srf_engine::Json message = srf_engine::Json::object();
  message["type"] = std::string("changed");
  message["topic"] = topic;
  message["origin"] = wire.size() > topic.size() ? wire.substr(topic.size() + 1) : std::string();
  const std::string text = message.dump();
  return std::make_shared<const std::vector<std::uint8_t>>(text.begin(), text.end());
}
}  // namespace

void HttpServer::tell_picked() {
  if (!picked_handler_) return;
  std::lock_guard<std::mutex> turn(picked_mutex_);
  std::set<std::string> all;
  {
    std::lock_guard<std::mutex> lock(clients_mutex_);
    for (const auto& client : clients_) all.insert(client->picked.begin(), client->picked.end());
  }
  if (!all.empty()) picked_handler_({all.begin(), all.end()});
}

void HttpServer::listen(Client& client, const srf_engine::Json& message) {
  std::set<std::string> topics;
  if (message["topics"].is_array())
    for (const auto& topic : message["topics"].as_array()) topics.insert(topic.as_string());
  std::lock_guard<std::mutex> lock(cache_mutex_);
  if (message["fresh"].as_bool(false)) client.listens.clear(), client.given.clear();  // 화면이 받은 것을 비웠다
  for (const auto& [topic_name, frames] : cache_) {
    const std::string topic = base_topic(topic_name);
    if (frames.empty() || on_demand_topics_.count(topic) == 0 || topics.count(topic) == 0 || client.listens.count(topic) != 0) continue;
    if (client.given[topic_name].lock() == frames.back()) continue;  // 전에 받은 그대로다 (화면이 들고 있다)
    client.given[topic_name] = frames.back();
    client.enqueue(0x2, frames.back(), topic_name, false, true);
  }
  // 그만 듣는 토픽: 가던 것은 그만 보낸다 (화면도 모으던 것을 버린다)
  std::erase_if(client.given, [&](const auto& entry) {
    if (topics.count(base_topic(entry.first)) != 0 || !client.drop(entry.first)) return false;
    client.enqueue(0x1, changed_message(entry.first));
    return true;
  });
  client.listens = std::move(topics);
}

void HttpServer::broadcast_binary(std::vector<std::uint8_t> body) {
  const auto topic_name = frame_topic(body);
  bool keep = topic_name && cacheable(*topic_name), keep_all = false, on_demand = false;
  if (topic_name) {
    std::lock_guard<std::mutex> lock(cache_mutex_);
    keep = keep || latched_topics_.count(base_topic(*topic_name)) != 0;
    keep_all = keep_all_topics_.count(base_topic(*topic_name)) != 0;
    on_demand = on_demand_topics_.count(base_topic(*topic_name)) != 0;
  }
  if (topic_name) {
    const int period = throttle_period_ms(*topic_name);
    if (period > 0) {
      std::lock_guard<std::mutex> lock(throttle_mutex_);
      const auto now = std::chrono::steady_clock::now();
      auto& last = last_forward_[*topic_name];
      if (last.time_since_epoch().count() != 0 &&
          now - last < std::chrono::milliseconds(period)) {
        return;  // 이번 프레임은 버린다 (렌더 주기보다 빠름)
      }
      last = now;
    }
  }
  std::vector<std::shared_ptr<Client>> clients;
  {
    std::lock_guard<std::mutex> lock(clients_mutex_);
    clients = clients_;
  }
  if (clients.empty() && !keep) {
    return;  // 브라우저도 없고 캐시할 프레임도 아니면 만들지 않는다
  }
  auto frame = std::make_shared<const std::vector<std::uint8_t>>(std::move(body));
  const std::string name = topic_name ? *topic_name : std::string{};
  const bool newest = keep && base_topic(name) != "tf_static";
  std::unique_lock<std::mutex> cache_lock(cache_mutex_, std::defer_lock);
  if (keep) {
    cache_lock.lock();
    auto& frames = cache_[name];
    if (!newest) {
      // 정적 TF는 발행자별로 나뉘어 오므로 모두 보관한다. 늦게 붙은 브라우저가
      // map→odom만 또는 URDF 고정 관절만 받아 스캔/맵이 사라지는 문제를 막는다.
      if (frames.size() >= 64) {
        frames.erase(frames.begin());
      }
      frames.push_back(frame);
    } else {
      frames.assign(1, frame);
    }
    std::lock_guard<std::mutex> lock(clients_mutex_);  // 캐시를 바꾼 사이 붙은 화면까지
    clients = clients_;
  }
  for (const auto& client : clients) {
    if (!client || !client->alive.load()) continue;
    if (keep && on_demand && client->parts) {
      if (client->listens.count(base_topic(name)) == 0) {
        if (client->given.erase(name) != 0) {  // 듣지 않는 사이 바뀌었다: 들고 있던 것은 옛 것이다
          client->enqueue(0x1, changed_message(name));
        }
        continue;
      }
      client->given[name] = frame;
    }
    client->enqueue(0x2, frame, name, keep_all || keep, newest);
  }
}

void HttpServer::broadcast_text(const std::string& text) {
  std::vector<std::shared_ptr<Client>> clients;
  {
    std::lock_guard<std::mutex> lock(clients_mutex_);
    clients = clients_;
  }
  if (clients.empty()) {
    return;
  }
  auto frame = std::make_shared<const std::vector<std::uint8_t>>(text.begin(), text.end());
  for (const auto& client : clients) {
    if (client && client->alive.load()) {
      client->enqueue(0x1, frame);
    }
  }
}

void HttpServer::set_latched(const std::string& topic, bool latched) {
  std::lock_guard<std::mutex> lock(cache_mutex_);
  if (latched) {
    latched_topics_.insert(topic);
  } else {
    latched_topics_.erase(topic);
    std::erase_if(cache_, [&](const auto& entry) { return base_topic(entry.first) == topic; });  // 앱마다 따로 쌓인 것까지
  }
}

void HttpServer::set_on_demand(const std::string& topic) {
  std::lock_guard<std::mutex> lock(cache_mutex_);
  on_demand_topics_.insert(topic);
}

void HttpServer::forget(const std::string& topic) {
  std::lock_guard<std::mutex> lock(cache_mutex_);
  std::erase_if(cache_, [&](const auto& entry) { return base_topic(entry.first) == topic; });
}

void HttpServer::set_keep_all(const std::string& topic, bool keep_all) {
  std::lock_guard<std::mutex> lock(cache_mutex_);
  if (keep_all) keep_all_topics_.insert(topic);
  else keep_all_topics_.erase(topic);
}

void HttpServer::clear_cache() {
  std::lock_guard<std::mutex> lock(cache_mutex_);
  cache_.clear();
}

}  // namespace srf_viz::web
